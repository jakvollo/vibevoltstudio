#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace VibeVolt::Bridge {
using Word = uint32_t;
using Atomic = std::atomic<Word>;
static_assert(Atomic::is_always_lock_free);
constexpr unsigned slots = 8;
constexpr unsigned capacity = 8192;
// LoopSend/LoopReturn are the two ends of the FX loop on one DAW insert.
enum Mode : Word { Send, Return, Insert, LoopSend, LoopReturn };

// Exactly one producer and one consumer per direction. No allocations, waits
// or OS calls in process(). Tags discard samples from a previous connection.
// Consumer-side state of a loop queue.
struct Cushion {
  unsigned peak = 0, extra = 0;
  bool primed = false;
};

struct Queue {
  struct Frame { float l, r; Word session; };
  Atomic write{0}, read{0};
  Atomic block{0}; // largest block the producer has pushed
  Frame frames[capacity];

  bool push(const float* l, const float* r, unsigned n, Word session) noexcept {
    const Word w = write.load(std::memory_order_relaxed);
    if (n > capacity || w - read.load(std::memory_order_acquire) > capacity - n) return false;
    for (unsigned i = 0; i < n; ++i)
      frames[(w+i) % capacity] = {l && std::isfinite(l[i]) ? l[i] : 0.f,
                                  r && std::isfinite(r[i]) ? r[i] : 0.f, session};
    if (n > block.load(std::memory_order_relaxed)) block.store(n, std::memory_order_relaxed);
    write.store(w+n, std::memory_order_release);
    return true;
  }

  void pop(float* l, float* r, unsigned n, Word session) noexcept {
    Word pos = read.load(std::memory_order_relaxed);
    const Word end = write.load(std::memory_order_acquire);
    unsigned i = 0;
    while (pos != end && i < n) {
      const auto& f = frames[pos++ % capacity];
      if (f.session != session) continue;
      l[i] = f.l;
      r[i++] = f.r;
    }
    read.store(pos, std::memory_order_release);
    std::fill(l+i, l+n, 0.f);
    std::fill(r+i, r+n, 0.f);
  }
  void discard() noexcept { read.store(write.load(std::memory_order_acquire), std::memory_order_release); }
  // Consumer side of the FX loop. A DAW gives both ends blocks of different sizes and in
  // either order, so keep one largest block in reserve and never drop samples while the
  // backlog stays inside that window. An underrun refills the reserve and widens it.
  void popSteady(float* l, float* r, unsigned n, Word session, Cushion& c) noexcept {
    c.peak = std::max({c.peak, n, block.load(std::memory_order_relaxed)});
    const unsigned reserve = std::min(c.peak + c.extra, capacity / 4);
    const Word end = write.load(std::memory_order_acquire);
    const Word queued = end - read.load(std::memory_order_relaxed);
    if (c.primed ? queued < n : queued < n + reserve) {
      if (c.primed) c.extra = std::min(c.extra + c.peak / 2 + 1, capacity / 4);
      c.primed = false;
      std::fill_n(l, n, 0.f);
      std::fill_n(r, n, 0.f);
      return;
    }
    // First block, or one side stalled for a while: jump to the reserve once.
    if (!c.primed || queued > n + 2 * reserve + c.peak)
      read.store(end - n - reserve, std::memory_order_release);
    c.primed = true;
    pop(l, r, n, session);
  }
};

struct Slot {
  Atomic host{0}, rate{0}, sender{0}, receiver{0};
  Atomic panel{0}, ink{0}, accent{0}, pixel{0};
  Queue in, out;
  Atomic loopReader{0}, loopWriter{0};
  Queue loopOut, loopIn;
};
struct Bank {
  Atomic serial{0}, users{0};
  Slot bus[slots];
  Word token() noexcept { return serial.fetch_add(1) + 1; }
};

// Each module maps the same process-local audio bank. Lifetime is independent
// of activation and no raw pointers cross the module boundary.
class Mapping {
  Bank* bank_ = nullptr;
  void* handle_ = nullptr;
  char name_[96]{};
public:
  Mapping() noexcept;
  ~Mapping();
  Mapping(const Mapping&) = delete;
  Mapping& operator=(const Mapping&) = delete;
  Bank* get() const noexcept { return bank_; }
};

class Host {
  Slot* slot = nullptr;
  unsigned index = 0;
  Word id = 0;
  Cushion loopCushion;
public:
  Host() = default;
  Host(const Host&) = delete;
  ~Host() { close(); }
  unsigned open(Bank* bank, Word rate) noexcept {
    close();
    if (!bank) return 0;
    id = bank->token();
    for (unsigned i=0; i<slots; ++i) {
      auto& s = bank->bus[i];
      Word empty = 0;
      if (!s.host.compare_exchange_strong(empty, id)) continue;
      s.accent.store(0);
      s.in.discard();
      s.loopIn.discard();
      s.loopOut.block.store(0);
      loopCushion = {};
      s.rate.store(rate);
      slot = &s;
      return index = i+1;
    }
    return 0;
  }
  void close() noexcept {
    if (!slot) return;
    slot->rate.store(0);
    slot->host.store(0);
    slot->sender.store(0);
    slot->receiver.store(0);
    slot->loopReader.store(0);
    slot->loopWriter.store(0);
    slot = nullptr;
    index = 0;
  }
  unsigned number() const noexcept { return index; }
  bool paired() const noexcept {
    return slot && (slot->sender.load(std::memory_order_relaxed) != 0 ||
                    slot->receiver.load(std::memory_order_relaxed) != 0 ||
                    slot->loopReader.load(std::memory_order_relaxed) != 0 ||
                    slot->loopWriter.load(std::memory_order_relaxed) != 0);
  }
  // Bit 0: LOOP SEND connected, bit 1: LOOP RET connected.
  unsigned loopState() const noexcept {
    if (!slot) return 0;
    return (slot->loopReader.load(std::memory_order_relaxed) ? 1u : 0u) |
           (slot->loopWriter.load(std::memory_order_relaxed) ? 2u : 0u);
  }
  // Drains the return queue even when no rack uses the loop, so LOOP RET never backs up.
  // False unless both ends are connected: the loop block then passes audio straight through.
  bool loopReceive(float* l, float* r, unsigned n) noexcept {
    if (!slot || n > capacity) return false;
    const auto writer = slot->loopWriter.load();
    if (!writer || !slot->loopReader.load()) { slot->loopIn.discard(); loopCushion = {}; return false; }
    slot->loopIn.popSteady(l, r, n, writer, loopCushion);
    return true;
  }
  bool loopSend(const float* l, const float* r, unsigned n) noexcept {
    if (!slot) return false;
    const auto reader = slot->loopReader.load();
    return reader && slot->loopOut.push(l, r, n, reader);
  }
  bool receive(float* l, float* r, unsigned n) noexcept {
    if (!slot || n > capacity) return false;
    const auto sender = slot->sender.load();
    if (!sender) { slot->in.discard(); return false; }
    slot->in.pop(l, r, n, sender);
    return true;
  }
  bool route(const float* l, const float* r, unsigned n) noexcept {
    if (!slot) return false;
    const auto receiver = slot->receiver.load();
    return receiver && slot->out.push(l, r, n, receiver);
  }
};

class Client {
  Slot* slot = nullptr;
  Word id = 0, host = 0;
  Mode mode = Send;
  Cushion loopCushion;
  static bool sends(Mode m) noexcept { return m == Send || m == Insert; }
  static bool receives(Mode m) noexcept { return m == Return || m == Insert; }
public:
  Client() = default;
  Client(const Client&) = delete;
  ~Client() { close(); }
  void close() noexcept {
    loopCushion = {};
    if (!slot) return;
    if (sends(mode)) slot->sender.store(0);
    if (receives(mode)) slot->receiver.store(0);
    if (mode == LoopSend) slot->loopReader.store(0);
    if (mode == LoopReturn) slot->loopWriter.store(0);
    slot = nullptr;
  }
  bool connect(Bank* bank, unsigned target, Word rate, Mode next) noexcept {
    Slot* s = bank && target && target <= slots ? &bank->bus[target-1] : nullptr;
    const auto peer = s ? s->host.load() : 0;
    if (!s || !peer || s->rate.load() != rate || !rate) { close(); return false; }
    if (slot == s && host == peer && mode == next) return true;
    close();
    id = bank->token();
    // Each direction of each path has exactly one owner.
    // Claim sender before receiver so a failed Insert never transiently zeroes the host's Main Mix.
    auto claim = [this](Atomic& owner) { Word empty = 0; return owner.compare_exchange_strong(empty, id); };
    if (sends(next) && !claim(s->sender)) {
      return false;
    }
    if (receives(next)) {
      if (!claim(s->receiver)) {
        if (next == Insert) s->sender.store(0);
        return false;
      }
      s->out.discard();
    }
    if (next == LoopSend) {
      if (!claim(s->loopReader)) return false;
      s->loopOut.discard();
    }
    if (next == LoopReturn) {
      if (!claim(s->loopWriter)) return false;
      s->loopIn.block.store(0);
    }
    mode = next;
    host = peer;
    slot = s;
    return true;
  }
  bool transfer(const float* l, const float* r, float* dstL, float* dstR, unsigned n) noexcept {
    if (!slot || slot->host.load() != host || n > capacity) { close(); return false; }
    if (sends(mode) && !slot->in.push(l, r, n, id)) { close(); return false; }
    if (mode == LoopReturn && !slot->loopIn.push(l, r, n, id)) { close(); return false; }
    if (receives(mode)) slot->out.pop(dstL, dstR, n, id);
    else if (mode == LoopSend) {
      slot->loopOut.popSteady(dstL, dstR, n, id, loopCushion);
    } else {
      std::fill_n(dstL, n, 0.f);
      std::fill_n(dstR, n, 0.f);
    }
    return true;
  }
};
} // namespace VibeVolt::Bridge

#pragma once
// Private Win32 view for the companion. Reuse the selected instrument's
// resolved palette without linking Blend2D or a second synth UI into the FX.
class BridgeView final : public EditorView {
  Mapping mapping;
  HWND child = nullptr;
  HFONT font = nullptr;
  static COLORREF color(Word c) { return RGB((c>>16)&255, (c>>8)&255, c&255); }
  int selected(ParamID param, int count) const {
    return int(std::lround(getController()->getParamNormalized(param)*count));
  }
  void set(ParamID param, double value) {
    auto* c = getController();
    c->beginEdit(param);
    c->setParamNormalized(param, value);
    c->performEdit(param, value);
    c->endEdit(param);
  }
  void click(int x, int y) {
    if (x >= 16 && x < 340 && y >= 64 && y < 94) {
      if ((x-16)%36 < 32) set(Target, double((x-16)/36)/8.);
    } else if (x >= 16 && x < 340 && y >= 108 && y < 142) {
      if ((x-16)%108 < 104) set(Direction, double((x-16)/108)/4.);
    } else if (x >= 16 && x < 340 && y >= 148 && y < 180) {
      if ((x-16)%162 < 158) set(Direction, double(3 + (x-16)/162)/4.);
    } else if (x >= 248 && x < 336 && y >= 12 && y < 40) {
      set(Bypass, selected(Bypass,1) ? 0. : 1.);
    }
  }
  void paint(HDC dc) {
    auto* bank = mapping.get();
    const int target = selected(Target,8), mode = selected(Direction,4);
    const bool bypass = selected(Bypass,1) != 0;
    Slot* s = bank && target > 0 && target <= 8 ? &bank->bus[target-1] : nullptr;
    const bool ready = s && s->rate.load();
    const bool themed = ready && s->accent.load();
    const auto bg = color(themed ? s->panel.load() : 0x12161e);
    const auto fg = color(themed ? s->ink.load() : 0xe7eff8);
    const auto ac = color(themed ? s->accent.load() : 0x42dbcb);
    const auto contrast = GetRValue(ac)*3 + GetGValue(ac)*6 + GetBValue(ac) > 1330
        ? RGB(8,12,16) : RGB(255,255,255);
    auto fill = [&](RECT r, COLORREF c) {
      SetDCBrushColor(dc,c);
      FillRect(dc,&r,reinterpret_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    };
    fill({0,0,352,224}, bg);
    fill({0,0,352,3}, ac);
    auto previous = SelectObject(dc, themed && s->pixel.load() ? GetStockObject(SYSTEM_FIXED_FONT)
                                                               : reinterpret_cast<HGDIOBJ>(font));
    SetBkMode(dc,TRANSPARENT);
    auto text = [&](RECT r, const wchar_t* name, COLORREF c, UINT align) {
      SetTextColor(dc,c);
      DrawTextW(dc,name,-1,&r,align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    };
    auto button = [&](RECT r, const wchar_t* label, bool active) {
      fill(r,active ? ac : fg);
      if (!active) { InflateRect(&r,-1,-1); fill(r,bg); }
      text(r,label,active ? contrast : fg,DT_CENTER);
    };
    text({16,10,242,40}, L"VIBEVOLT  /  BRIDGE", fg, DT_LEFT);
    button({248,12,336,40},L"BYPASS",bypass);
    text({16,41,336,62}, L"INSTANCE",fg,DT_LEFT);
    for (int i=0; i<=8; ++i) {
      const int x = 16+i*36;
      const wchar_t digit[] = {wchar_t(L'0'+i),0};
      button({x,64,x+32,94},i ? digit : L"OFF",target==i);
      if (i && bank && bank->bus[i-1].rate.load()) fill({x,96,x+32,99},ac);
    }
    const wchar_t* labels[] = {L"IN", L"OUT", L"IN+OUT"};
    for (int i=0; i<3; ++i) button({16+108*i,108,120+108*i,142}, labels[i],mode==i);
    button({16,148,174,180}, L"LOOP SEND", mode==3);
    button({178,148,336,180}, L"LOOP RET", mode==4);
    const wchar_t* routes[] = {L"TRACK  >  EXT IN", L"MASTER  >  TRACK", L"TRACK  >  EXT IN  >  MASTER  >  TRACK",
                               L"FX LOOP  >  TRACK EFFECTS", L"TRACK EFFECTS  >  FX LOOP"};
    text({16,187,336,219}, bypass || !target ? L"PASS THROUGH" :
         !ready ? L"INSTANCE OFFLINE" : routes[std::clamp(mode,0,4)], fg, DT_LEFT);
    SelectObject(dc,previous);
  }
  static LRESULT CALLBACK proc(HWND window, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR ref) {
    auto* self = reinterpret_cast<BridgeView*>(ref);
    switch (msg) {
      case WM_MOUSEACTIVATE: return MA_ACTIVATE;
      case WM_LBUTTONDOWN:
        self->click(LOWORD(l),HIWORD(l));
        InvalidateRect(window,nullptr,FALSE);
        return 0;
      case WM_TIMER:
        InvalidateRect(window,nullptr,FALSE);
        return 0;
      case WM_ERASEBKGND: return 1;
      case WM_PAINT: {
        PAINTSTRUCT ps{};
        auto dc = BeginPaint(window,&ps);
        self->paint(dc);
        EndPaint(window,&ps);
        return 0;
      }
      case WM_NCDESTROY:
        KillTimer(window,1);
        RemoveWindowSubclass(window,proc,id);
        self->child = nullptr;
        break;
    }
    return DefSubclassProc(window,msg,w,l);
  }
public:
  explicit BridgeView(EditController* c) : EditorView(c) {
    rect = ViewRect(0,0,352,224);
    font = CreateFontW(-14,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,0,L"Segoe UI");
  }
  ~BridgeView() override {
    if (child) DestroyWindow(child);
    if (font) DeleteObject(font);
  }
  tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
    return type && !std::strcmp(type,kPlatformTypeHWND) ? kResultTrue : kResultFalse;
  }
  tresult PLUGIN_API attached(void* parent, FIDString type) override {
    if (child || !parent || isPlatformTypeSupported(type)!=kResultTrue) return kResultFalse;
    child = CreateWindowExW(0,L"STATIC",L"",WS_VISIBLE|WS_CHILD|SS_NOTIFY,0,0,352,224,
                            static_cast<HWND>(parent),nullptr,nullptr,nullptr);
    if (!child) return kResultFalse;
    if (!SetWindowSubclass(child,proc,1,reinterpret_cast<DWORD_PTR>(this))) {
      DestroyWindow(child);
      child = nullptr;
      return kResultFalse;
    }
    SetTimer(child,1,200,nullptr);
    return EditorView::attached(parent,type);
  }
  tresult PLUGIN_API removed() override {
    if (child) DestroyWindow(child);
    return EditorView::removed();
  }
};

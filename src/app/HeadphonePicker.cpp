#include "app/App.h"

namespace
{

  std::vector<apo::OnlineHeadphone> LoadOnlineIndex()
  {
    std::filesystem::path cache =
        SettingsPath().parent_path() / "autoeq-index.md";
    std::error_code ec;
    auto age = std::filesystem::file_time_type::clock::now() -
               std::filesystem::last_write_time(cache, ec);
    if (ec || age > std::chrono::days(7)) {
      if (auto text =
              apo::HttpGet(std::string(apo::kAutoEqResultsUrl) + "INDEX.md")) {
        std::filesystem::create_directories(cache.parent_path(), ec);
        apo::WriteTextFileAtomic(cache, *text);
        return apo::ParseAutoEqIndex(*text);
      }
    }
    if (auto text = apo::ReadTextFile(cache))
      return apo::ParseAutoEqIndex(*text);
    return {};
  }

  struct HeadphonePicker {
    HWND window = nullptr, target = nullptr, search = nullptr, list = nullptr;
    std::vector<std::filesystem::path> files;
    std::vector<apo::HeadphoneEq> eqs;
    std::vector<apo::OnlineHeadphone> online;
    bool isOnline = false;
    std::vector<std::wstring> labels;
    HWND owner = nullptr;
    HBRUSH background = nullptr, field = nullptr;
    HFONT font = nullptr, smallFont = nullptr, iconFont = nullptr;
    size_t targetIndex = 0;
    float scale = 1.0f;
    bool done = false;
  };

  HeadphonePicker *g_picker = nullptr;
  constexpr int kPickerTarget = 10, kPickerSearch = 11, kPickerList = 12;

  std::wstring Lower(std::wstring s)
  {
    CharLowerBuffW(s.data(), static_cast<DWORD>(s.size()));
    return s;
  }

  void FillPickerList(HeadphonePicker &p)
  {
    wchar_t buffer[256]{};
    GetWindowTextW(p.search, buffer, 256);
    std::wstring query = Lower(buffer);
    SendMessageW(p.list, WM_SETREDRAW, FALSE, 0);
    SendMessageW(p.list, LB_RESETCONTENT, 0, 0);
    for (size_t i = 0; i < p.labels.size(); ++i) {
      if (!query.empty() &&
          Lower(p.labels[i]).find(query) == std::wstring::npos)
        continue;
      LRESULT row = SendMessageW(p.list, LB_ADDSTRING, 0,
                                 reinterpret_cast<LPARAM>(p.labels[i].c_str()));
      SendMessageW(p.list, LB_SETITEMDATA, row, static_cast<LPARAM>(i));
    }
    SendMessageW(p.list, LB_SETCURSEL, 0, 0);
    SendMessageW(p.list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(p.list, nullptr, TRUE);
  }

  void LoadPickerTarget(HeadphonePicker &p)
  {
    size_t index = p.targetIndex;
    if (index > p.files.size())
      return;
    HCURSOR old = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    p.labels.clear();
    p.isOnline = index == 0;
    if (p.isOnline) {
      if (p.online.empty())
        p.online = LoadOnlineIndex();
      for (const apo::OnlineHeadphone &h : p.online)
        p.labels.push_back(FromUtf8(h.name) + L"\t" + FromUtf8(h.source) +
                           (h.rig.empty() ? L"" : L" on " + FromUtf8(h.rig)));
    } else {
      p.eqs = apo::LoadAutoEq(p.files[index - 1]);
      std::ranges::sort(p.eqs, {}, &apo::HeadphoneEq::name);
      for (const apo::HeadphoneEq &eq : p.eqs)
        p.labels.push_back(FromAnsi(eq.name) + L"\t" + FromAnsi(eq.source) +
                           L", " + FromAnsi(eq.category));
    }
    SetCursor(old);
    if (p.isOnline && p.online.empty())
      ShowError(p.window, L"Couldn't download the AutoEQ list. Check your "
                          L"internet connection, or pick a saved list.");
    FillPickerList(p);
  }

  void ApplyPickerSelection(HeadphonePicker &p)
  {
    LRESULT row = SendMessageW(p.list, LB_GETCURSEL, 0, 0);
    if (row == LB_ERR)
      return;
    size_t index =
        static_cast<size_t>(SendMessageW(p.list, LB_GETITEMDATA, row, 0));
    if (p.isOnline) {
      if (index >= p.online.size())
        return;
      HCURSOR old = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
      auto text = apo::HttpGet(apo::ParametricEqUrl(p.online[index]));
      SetCursor(old);
      if (!text) {
        ShowError(p.window, L"Couldn't download this headphone's EQ.");
        return;
      }
      if (ApplyImported(p.owner, apo::ImportProfile(apo::ParseConfig(*text)),
                        L"The downloaded EQ had no filters.")) {
        g_app.view->SetMessage(L"Applied the AutoEQ correction for " +
                               FromUtf8(p.online[index].name) + L".");
        AfterInput(p.owner, true);
        p.done = true;
      }
      return;
    }
    if (index >= p.eqs.size())
      return;
    const apo::HeadphoneEq &eq = p.eqs[index];
    apo::Profile profile;
    profile.preampDb = eq.preampDb;
    profile.bands = eq.bands;
    g_app.view->ImportProfile(std::move(profile));
    g_app.view->SetMessage(L"Applied the " + FromAnsi(eq.name) +
                           L" correction.");
    AfterInput(p.owner, true);
    p.done = true;
  }

  void DrawPickerRow(const HeadphonePicker &p, const DRAWITEMSTRUCT &item)
  {
    HDC dc = item.hDC;
    RECT r = item.rcItem;
    bool selected = item.itemState & ODS_SELECTED;
    apo::Color selection = g_app.palette.accent;
    selection.alpha = 0.22f;
    if (selected)
      apo::FillSolid(dc, r, Blend(selection, g_app.palette.background));
    else
      FillRect(dc, &r, p.background);
    if (item.itemID == static_cast<UINT>(-1) ||
        item.itemData >= p.labels.size())
      return;
    const std::wstring &label = p.labels[item.itemData];
    size_t tab = label.find(L'\t');
    std::wstring name = label.substr(0, tab);
    std::wstring detail =
        tab == std::wstring::npos ? std::wstring() : label.substr(tab + 1);
    SetBkMode(dc, TRANSPARENT);
    int pad = static_cast<int>(12 * p.scale);
    RECT text{r.left + pad, r.top, r.right - pad, r.bottom};
    SelectObject(dc, p.smallFont);
    SetTextColor(dc, ToColorRef(g_app.palette.secondaryLabel.rgb));
    SIZE detailSize{};
    GetTextExtentPoint32W(dc, detail.c_str(), static_cast<int>(detail.size()),
                          &detailSize);
    DrawTextW(dc, detail.c_str(), -1, &text,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    text.right -= detailSize.cx + pad;
    SelectObject(dc, p.font);
    SetTextColor(dc, ToColorRef(g_app.palette.label.rgb));
    DrawTextW(dc, name.c_str(), -1, &text,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
  }

  std::wstring PickerTargetText(const HeadphonePicker &p)
  {
    if (p.targetIndex == 0)
      return L"Latest from AutoEQ (online)";
    return FromUtf8(apo::AutoEqTargetName(p.files[p.targetIndex - 1])) +
           L" (saved)";
  }

  void DrawPickerButton(const HeadphonePicker &p, const DRAWITEMSTRUCT &item)
  {
    HDC dc = item.hDC;
    RECT r = item.rcItem;
    FillRect(dc, &r, p.background);
    bool primary = item.CtlID == IDOK;
    bool pressed = item.itemState & ODS_SELECTED;
    apo::Color fill = primary ? g_app.palette.accent : g_app.palette.label;
    if (!primary)
      fill.alpha = pressed ? 0.12f : 0.07f;
    else if (pressed)
      fill.alpha = 0.85f;
    apo::FillRoundRect(dc, r, 4.0f * p.scale,
                       Blend(fill, g_app.palette.background));

    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, p.font);
    SetTextColor(dc, ToColorRef(primary ? g_app.palette.onAccent.rgb
                                        : g_app.palette.label.rgb));
    int pad = static_cast<int>(10 * p.scale);
    if (item.CtlID == static_cast<UINT>(kPickerTarget)) {
      RECT text{r.left + pad, r.top, r.right - pad * 3, r.bottom};
      std::wstring label = PickerTargetText(p);
      DrawTextW(dc, label.c_str(), -1, &text,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      SelectObject(dc, p.iconFont);
      SetTextColor(dc, ToColorRef(g_app.palette.secondaryLabel.rgb));
      RECT chevron{r.right - pad * 3, r.top, r.right - pad, r.bottom};
      DrawTextW(dc, L"\xE70D", -1, &chevron,
                DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    } else {
      wchar_t label[32]{};
      GetWindowTextW(item.hwndItem, label, 32);
      DrawTextW(dc, label, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    if (item.itemState & ODS_FOCUS) {
      HBRUSH ring = CreateSolidBrush(ToColorRef(g_app.palette.accent.rgb));
      FrameRect(dc, &r, ring);
      DeleteObject(ring);
    }
  }

  void ShowPickerTargetMenu(HeadphonePicker &p)
  {
    HMENU menu = CreatePopupMenu();
    for (size_t i = 0; i <= p.files.size(); ++i) {
      size_t saved = p.targetIndex;
      p.targetIndex = i;
      std::wstring label = PickerTargetText(p);
      p.targetIndex = saved;
      AppendMenuW(menu, MF_STRING | (i == p.targetIndex ? MF_CHECKED : 0),
                  static_cast<UINT_PTR>(i + 1), label.c_str());
    }
    RECT r;
    GetWindowRect(p.target, &r);
    UINT id = apo::ShowPopupMenu(
        p.window, menu,
        POINT{r.left, r.bottom + static_cast<LONG>(4 * p.scale)},
        apo::MenuAnchor::TopLeft, g_app.palette);
    DestroyMenu(menu);
    if (id == 0 || id - 1 == p.targetIndex)
      return;
    p.targetIndex = id - 1;
    InvalidateRect(p.target, nullptr, FALSE);
    LoadPickerTarget(p);
  }

  LRESULT CALLBACK PickerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
  {
    HeadphonePicker *p = g_picker;
    switch (msg) {
    case WM_ERASEBKGND:
      if (!p)
        break;
      {
        RECT r;
        GetClientRect(hwnd, &r);
        FillRect(reinterpret_cast<HDC>(wp), &r, p->background);
      }
      return 1;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORBTN: {
      if (!p)
        break;
      HDC dc = reinterpret_cast<HDC>(wp);
      bool isField =
          msg == WM_CTLCOLOREDIT ||
          (msg == WM_CTLCOLORLISTBOX && reinterpret_cast<HWND>(lp) != p->list);
      SetTextColor(dc, ToColorRef(msg == WM_CTLCOLORSTATIC
                                      ? g_app.palette.secondaryLabel.rgb
                                      : g_app.palette.label.rgb));
      apo::Color fieldColor = g_app.palette.label;
      fieldColor.alpha = 0.07f;
      SetBkColor(dc, isField ? Blend(fieldColor, g_app.palette.background)
                             : ToColorRef(g_app.palette.background.rgb));
      return reinterpret_cast<LRESULT>(isField ? p->field : p->background);
    }
    case WM_MEASUREITEM: {
      auto *item = reinterpret_cast<MEASUREITEMSTRUCT *>(lp);
      item->itemHeight = static_cast<UINT>(32 * (p ? p->scale : 1.0f));
      return TRUE;
    }
    case WM_DRAWITEM:
      if (p && wp == kPickerList) {
        DrawPickerRow(*p, *reinterpret_cast<DRAWITEMSTRUCT *>(lp));
        return TRUE;
      }
      if (p) {
        DrawPickerButton(*p, *reinterpret_cast<DRAWITEMSTRUCT *>(lp));
        return TRUE;
      }
      break;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC dc = BeginPaint(hwnd, &ps);
      if (p) {
        RECT client;
        GetClientRect(hwnd, &client);
        int y = client.bottom - static_cast<int>(60 * p->scale);
        RECT sep{0, y, client.right, y + 1};
        apo::FillSolid(
            dc, sep, Blend(g_app.palette.separator, g_app.palette.background));
        RECT box{
            static_cast<int>(16 * p->scale), static_cast<int>(16 * p->scale),
            static_cast<int>(444 * p->scale), static_cast<int>(48 * p->scale)};
        apo::Color fieldColor = g_app.palette.label;
        fieldColor.alpha = 0.07f;
        apo::FillRoundRect(dc, box, 4.0f * p->scale,
                           Blend(fieldColor, g_app.palette.background));
      }
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_COMMAND:
      if (!p)
        break;
      if (LOWORD(wp) == kPickerSearch && HIWORD(wp) == EN_CHANGE)
        FillPickerList(*p);
      else if (LOWORD(wp) == kPickerTarget)
        ShowPickerTargetMenu(*p);
      else if ((LOWORD(wp) == kPickerList && HIWORD(wp) == LBN_DBLCLK) ||
               LOWORD(wp) == IDOK)
        ApplyPickerSelection(*p);
      else if (LOWORD(wp) == IDCANCEL)
        p->done = true;
      return 0;
    case WM_CLOSE:
      if (p)
        p->done = true;
      return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
  }

}

void ShowHeadphonePicker(HWND owner)
{
  HeadphonePicker p;
  p.owner = owner;
  p.files = apo::FindAutoEqFiles(ConfigDir());

  HINSTANCE instance = GetModuleHandleW(nullptr);
  WNDCLASSW wc{};
  wc.lpfnWndProc = PickerProc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = L"ApoGUI.Headphones";
  RegisterClassW(&wc);

  float scale = GetDpiForWindow(owner) / 96.0f;
  auto px = [&](int dips) { return static_cast<int>(dips * scale); };
  RECT ownerRect{};
  GetWindowRect(owner, &ownerRect);
  RECT frame{0, 0, px(460), px(480)};
  AdjustWindowRectExForDpi(&frame, WS_CAPTION | WS_SYSMENU, FALSE,
                           WS_EX_DLGMODALFRAME, GetDpiForWindow(owner));
  int width = frame.right - frame.left, height = frame.bottom - frame.top;
  p.window = CreateWindowExW(WS_EX_DLGMODALFRAME, wc.lpszClassName,
                             L"Find my headphones", WS_CAPTION | WS_SYSMENU,
                             (ownerRect.left + ownerRect.right - width) / 2,
                             (ownerRect.top + ownerRect.bottom - height) / 2,
                             width, height, owner, nullptr, instance, nullptr);
  if (!p.window)
    return;
  apo::ApplyWindowAppearance(p.window, g_app.palette);
  p.scale = scale;
  g_picker = &p;
  apo::Color fieldColor = g_app.palette.label;
  fieldColor.alpha = 0.07f;
  p.background = CreateSolidBrush(ToColorRef(g_app.palette.background.rgb));
  p.field = CreateSolidBrush(Blend(fieldColor, g_app.palette.background));

  p.font = apo::CreateUiFont(px(14));
  p.smallFont = apo::CreateUiFont(px(12));
  p.iconFont = apo::CreateFaceFont(L"Segoe Fluent Icons", px(12));
  HFONT font = p.font;
  const wchar_t *theme =
      g_app.palette.dark ? L"DarkMode_Explorer" : L"Explorer";
  auto control = [&](const wchar_t *cls, const wchar_t *text, DWORD style,
                     int id, int x, int y, int w, int h) {
    HWND child = CreateWindowExW(
        0, cls, text, WS_CHILD | WS_VISIBLE | style, px(x), px(y), px(w), px(h),
        p.window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance,
        nullptr);
    SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    SetWindowTheme(child, theme, nullptr);
    return child;
  };
  p.search = control(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, kPickerSearch,
                     26, 22, 408, 20);
  SetWindowTheme(p.search, nullptr, nullptr);
  SendMessageW(p.search, EM_SETCUEBANNER, TRUE,
               reinterpret_cast<LPARAM>(L"Search headphones"));
  p.target = control(L"BUTTON", L"", BS_OWNERDRAW | WS_TABSTOP, kPickerTarget,
                     16, 56, 428, 32);
  p.list = control(L"LISTBOX", L"",
                   LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWFIXED |
                       WS_VSCROLL | WS_TABSTOP,
                   kPickerList, 16, 96, 428, 316);
  control(L"BUTTON", L"Cancel", BS_OWNERDRAW | WS_TABSTOP, IDCANCEL, 248, 436,
          96, 32);
  control(L"BUTTON", L"Apply", BS_OWNERDRAW | WS_TABSTOP, IDOK, 352, 436, 92,
          32);

  g_picker = &p;
  EnableWindow(owner, FALSE);
  ShowWindow(p.window, SW_SHOW);
  LoadPickerTarget(p);
  SetFocus(p.search);

  MSG msg{};
  while (!p.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
    if (msg.message == WM_KEYDOWN && msg.hwnd == p.search &&
        (msg.wParam == VK_DOWN || msg.wParam == VK_UP)) {
      SendMessageW(p.list, msg.message, msg.wParam, msg.lParam);
      continue;
    }
    if (apo::SelectAllInEdit(msg))
      continue;
    if (IsDialogMessageW(p.window, &msg))
      continue;
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  if (msg.message == WM_QUIT)
    PostQuitMessage(static_cast<int>(msg.wParam));
  g_picker = nullptr;
  EnableWindow(owner, TRUE);
  DestroyWindow(p.window);
  DeleteObject(p.font);
  DeleteObject(p.smallFont);
  DeleteObject(p.iconFont);
  DeleteObject(p.background);
  DeleteObject(p.field);
  SetForegroundWindow(owner);
}

/*
 * PROJECT:     LiberNT Explorer
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Liber Start menu
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include "precomp.h"

#include "libershell.h"
#include "startmodel.h"
#include "experience.h"

using namespace LiberUI;

#define LIBER_START_TILES_MAX (LIBER_START_COLUMNS_MAX * LIBER_START_ROWS_MAX)
#define LIBER_START_RECENT    (LIBER_START_RECENT_ROWS * 2)
#define LIBER_START_FOOTER_H  68

#define LIBER_CLASSIC_ROWS    10
#define LIBER_CLASSIC_ROW_H   40
#define LIBER_CLASSIC_PLACE_H 36
#define LIBER_CLASSIC_LIST_W  300
#define LIBER_CLASSIC_SIDE_W  200
#define LIBER_CLASSIC_SCROLL  3

#define LIBER_START_PIN_CHARS (64 * MAX_PATH + 1)

#define LIBER_POWER_USER   0x1
#define LIBER_POWER_SYSTEM 0x2

C_ASSERT(LIBER_CLASSIC_ROWS <= LIBER_START_TILES_MAX);

enum
{
    LSM_PIN_START = 1,
    LSM_UNPIN_START,
    LSM_PIN_TASKBAR,
    LSM_OPEN_LOCATION
};

class CLiberStart;
static void LiberStart_TileMenu(SM2ITEM *item, POINT screen);

enum
{
    LST_POWER = 1,
    LST_ALL_APPS,
    LST_MORE,
    LST_USER,
    LST_SHUTDOWN,
    LST_TILE = 100,
    LST_RECENT = 200,
    LST_PLACE = 300
};

static RectF Mirror(const RectF &box, RectF rc, BOOL rtl)
{
    if (rtl)
        rc.X = box.X + box.Width - (rc.X - box.X) - rc.Width;
    return rc;
}

static UINT TextStart(BOOL rtl)
{
    return rtl ? TextRight : TextLeft;
}

static void PaintHover(Control *control, PaintContext &context, const RectF &rc, float radius)
{
    if (control->HasState(StateHover) || control->HasState(StatePressed) || control->HasState(StateFocused))
        context.Painter.FillRoundRect(rc, radius,
                                      context.Tokens.Color(control->HasState(StatePressed)
                                                               ? LIBER_COLOR_FILL_SUBTLE_PRESSED
                                                               : LIBER_COLOR_FILL_SUBTLE_HOVER));
}

static HICON LoadAppIcon(SM2ITEM *item)
{
    if (!lstrcmpiW(PathFindExtensionW(item->szPath), L".lnk"))
    {
        CComPtr<IShellLinkW> link;
        CComPtr<IPersistFile> persist;
        WCHAR location[MAX_PATH] = L"", expanded[MAX_PATH];
        int index = 0;
        HICON icon = NULL;

        if (SUCCEEDED(link.CoCreateInstance(CLSID_ShellLink, IID_IShellLinkW)) &&
            SUCCEEDED(link->QueryInterface(IID_PPV_ARG(IPersistFile, &persist))) &&
            SUCCEEDED(persist->Load(item->szPath, STGM_READ)) &&
            SUCCEEDED(link->GetIconLocation(location, _countof(location), &index)) && location[0])
        {
            DWORD cch = ExpandEnvironmentStringsW(location, expanded, _countof(expanded));
            if (cch && cch <= _countof(expanded) && ExtractIconExW(expanded, index, &icon, NULL, 1) && icon)
                return icon;
        }
        if (SM2GetTargetPath(item))
        {
            icon = SM2LoadShellIcon(item->szTargetPath, TRUE);
            if (icon)
                return icon;
        }
    }
    return SM2LoadShellIcon(item->szPath, TRUE);
}

class CAppTile : public Control
{
public:
    CAppTile(BOOL row, BOOL rtl) : m_Item(NULL), m_Depth(-1), m_Row(row), m_Rtl(rtl)
    {
        SetSize(-1, row ? LIBER_CLASSIC_ROW_H : LIBER_START_TILE_H);
    }

    void SetItem(SM2ITEM *item, BOOL keepSpace, int depth)
    {
        ATLASSERT(!item || !keepSpace);
        ATLASSERT(depth >= -1 && (depth < 0 || (m_Row && item)));
        ATLASSERT(!item || !item->bFolder || depth >= 0);
        m_Item = item;
        m_Depth = depth;
        SetVisible(item != NULL || keepSpace);
        SetFocusable(item != NULL);
        SetHitTestable(item != NULL);
        Invalidate();
    }

    SM2ITEM *Item() const { return m_Item; }
    void OnClick() { Raise(ControlClicked); }
    BOOL OnContextMenu(POINT screen)
    {
        if (!m_Item || m_Item->bFolder)
            return FALSE;
        LiberStart_TileMenu(m_Item, screen);
        return TRUE;
    }

protected:
    void PaintOverride(PaintContext &context)
    {
        RectF rc = ToRectF(Bounds());
        const ThemeTokens &tokens = context.Tokens;

        if (!m_Item)
            return;
        PaintHover(this, context, rc, (float)(m_Row ? LIBER_RADIUS_R6 : LIBER_RADIUS_CARD));
        if (m_Depth >= 0)
        {
            PaintTreeRow(context, rc);
            return;
        }
        if (!m_Item->bSmallTried)
        {
            m_Item->bSmallTried = TRUE;
            m_Item->hLargeIcon = LoadAppIcon(m_Item);
        }
        if (m_Row)
        {
            RectF icon = { rc.X + 8.0f, rc.Y + (rc.Height - 24.0f) / 2, 24.0f, 24.0f };
            RectF text = { rc.X + 42.0f, rc.Y, rc.Width - 50.0f, rc.Height };
            if (m_Item->hLargeIcon)
                context.Painter.Image(m_Item->hLargeIcon, Mirror(rc, icon, m_Rtl));
            context.Painter.Text(m_Item->szName, Mirror(rc, text, m_Rtl), LIBER_TYPE_BODY,
                                 tokens.Color(LIBER_COLOR_TEXT1), TextStart(m_Rtl) | TextMiddle | TextEllipsis);
            return;
        }
        RectF icon = { rc.X + (rc.Width - 40.0f) / 2, rc.Y + 12.0f, 40.0f, 40.0f };
        if (m_Item->hLargeIcon)
            context.Painter.Image(m_Item->hLargeIcon, icon);
        RectF text = { rc.X + 4.0f, rc.Y + 60.0f, rc.Width - 8.0f, 16.0f };
        context.Painter.Text(m_Item->szName, text, LIBER_TYPE_CAPTION, tokens.Color(LIBER_COLOR_TEXT1),
                             TextCenter | TextMiddle | TextEllipsis);
    }

private:
    void PaintTreeRow(PaintContext &context, const RectF &rc)
    {
        const ThemeTokens &tokens = context.Tokens;
        float indent = (float)LiberStart_TreeIndent(m_Depth);
        RectF icon = { rc.X + 28.0f + indent, rc.Y + (rc.Height - 24.0f) / 2, 24.0f, 24.0f };
        RectF text = { rc.X + 62.0f + indent, rc.Y, max(0.0f, rc.Width - 70.0f - indent), rc.Height };

        ATLASSERT(m_Row && m_Item);
        if (m_Item->bFolder)
        {
            RectF chevron = { rc.X + 8.0f + indent, rc.Y + (rc.Height - 16.0f) / 2, 16.0f, 16.0f };
            RectF glyph = { icon.X + 2.0f, icon.Y + 2.0f, 20.0f, 20.0f };
            /* FIXME: a collapsed folder keeps chevron_right in right-to-left until chevron_left_16_regular is added */
            context.Painter.Icon(m_Item->bExpanded ? L"chevron_down_16_regular" : L"chevron_right_16_regular",
                                 Mirror(rc, chevron, m_Rtl), tokens.Color(LIBER_COLOR_TEXT2));
            context.Painter.Icon(m_Item->bExpanded ? L"folder_open_20_regular" : L"folder_20_regular",
                                 Mirror(rc, glyph, m_Rtl), tokens.Color(LIBER_COLOR_TEXT1));
        }
        else
        {
            if (!m_Item->bSmallTried)
            {
                m_Item->bSmallTried = TRUE;
                m_Item->hLargeIcon = LoadAppIcon(m_Item);
            }
            if (m_Item->hLargeIcon)
                context.Painter.Image(m_Item->hLargeIcon, Mirror(rc, icon, m_Rtl));
        }
        context.Painter.Text(m_Item->szName, Mirror(rc, text, m_Rtl), LIBER_TYPE_BODY, tokens.Color(LIBER_COLOR_TEXT1),
                             TextStart(m_Rtl) | TextMiddle | TextEllipsis);
    }

    SM2ITEM *m_Item;
    int m_Depth;
    BOOL m_Row;
    BOOL m_Rtl;
};

class CRecentRow : public Control
{
public:
    CRecentRow(BOOL rtl) : m_Icon(NULL), m_Rtl(rtl)
    {
        m_Path[0] = m_Name[0] = m_When[0] = 0;
        SetSize(-1, LIBER_START_ROW_H);
    }

    ~CRecentRow()
    {
        Reset();
    }

    void Set(const LIBER_RECENT_FILE *file, const SYSTEMTIME *now, BOOL keepSpace)
    {
        ATLASSERT(!file || !keepSpace);
        Reset();
        if (file)
        {
            StringCchCopyW(m_Path, _countof(m_Path), file->szLink);
            StringCchCopyW(m_Name, _countof(m_Name), file->szName);
            LiberStart_FormatWhen(now, &file->stWritten, m_When, _countof(m_When));
            SHFILEINFOW sfi = { 0 };
            if (SHGetFileInfoW(m_Path, 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON))
                m_Icon = sfi.hIcon;
        }
        SetVisible(file != NULL || keepSpace);
        SetFocusable(file != NULL);
        SetHitTestable(file != NULL);
        Invalidate();
    }

    LPCWSTR Path() const { return m_Path; }
    void OnClick() { Raise(ControlClicked); }

protected:
    void PaintOverride(PaintContext &context)
    {
        RectF rc = ToRectF(Bounds());
        const ThemeTokens &tokens = context.Tokens;

        if (!m_Path[0])
            return;
        PaintHover(this, context, rc, (float)LIBER_RADIUS_R6);
        RectF icon = { rc.X + 12.0f, rc.Y + (rc.Height - 32.0f) / 2, 32.0f, 32.0f };
        if (m_Icon)
            context.Painter.Image(m_Icon, Mirror(rc, icon, m_Rtl));
        RectF name = { rc.X + 56.0f, rc.Y + 10.0f, rc.Width - 68.0f, 20.0f };
        RectF when = { rc.X + 56.0f, rc.Y + 30.0f, rc.Width - 68.0f, 16.0f };
        context.Painter.Text(m_Name, Mirror(rc, name, m_Rtl), LIBER_TYPE_BODY, tokens.Color(LIBER_COLOR_TEXT1),
                             TextStart(m_Rtl) | TextMiddle | TextEllipsis);
        context.Painter.Text(m_When, Mirror(rc, when, m_Rtl), LIBER_TYPE_CAPTION, tokens.Color(LIBER_COLOR_TEXT2),
                             TextStart(m_Rtl) | TextMiddle | TextEllipsis);
    }

private:
    void Reset()
    {
        if (m_Icon)
            DestroyIcon(m_Icon);
        m_Icon = NULL;
        m_Path[0] = 0;
    }

    WCHAR m_Path[MAX_PATH];
    WCHAR m_Name[MAX_PATH];
    WCHAR m_When[64];
    HICON m_Icon;
    BOOL m_Rtl;
};

class CSearchBox : public Widget
{
public:
    CSearchBox(LPCWSTR cue, BOOL rtl) : m_Rtl(rtl)
    {
        m_Query[0] = 0;
        StringCchCopyW(m_Cue, _countof(m_Cue), cue ? cue : L"");
        SetSize(-1, LIBER_CONTROL_LG);
    }

    LPCWSTR Query() const { return m_Query; }
    BOOL Append(WCHAR ch)
    {
        int len = lstrlenW(m_Query);
        if (len + 1 >= (int)_countof(m_Query))
            return FALSE;
        m_Query[len] = ch;
        m_Query[len + 1] = 0;
        Invalidate();
        return TRUE;
    }
    BOOL Backspace()
    {
        int len = lstrlenW(m_Query);
        if (len == 0)
            return FALSE;
        m_Query[len - 1] = 0;
        Invalidate();
        return TRUE;
    }
    void Clear()
    {
        m_Query[0] = 0;
        Invalidate();
    }

protected:
    void PaintOverride(PaintContext &context)
    {
        RectF rc = ToRectF(Bounds());
        const ThemeTokens &tokens = context.Tokens;
        float radius = rc.Height / 2;

        context.Painter.FillRoundRect(rc, radius, tokens.Color(m_Query[0] ? LIBER_COLOR_FILL_INPUT_FOCUS
                                                                          : LIBER_COLOR_FILL_INPUT));
        if (m_Query[0])
        {
            RectF ring = { rc.X - 1.0f, rc.Y - 1.0f, rc.Width + 2.0f, rc.Height + 2.0f };
            context.Painter.StrokeRoundRect(ring, radius + 1.0f, tokens.Color(LIBER_COLOR_ACCENT_RING), 2.0f);
        }
        else
        {
            context.Painter.StrokeRoundRect(rc, radius, tokens.Color(LIBER_COLOR_STROKE_CONTROL), 1.0f);
        }
        RectF icon = { rc.X + 13.0f, rc.Y + (rc.Height - 20.0f) / 2, 20.0f, 20.0f };
        context.Painter.Icon(L"search_20_regular", Mirror(rc, icon, m_Rtl), tokens.Color(LIBER_COLOR_TEXT2));
        RectF text = Mirror(rc, { rc.X + 41.0f, rc.Y, rc.Width - 53.0f, rc.Height }, m_Rtl);
        if (m_Query[0])
            context.Painter.Text(m_Query, text, LIBER_TYPE_BODY, tokens.Color(LIBER_COLOR_TEXT1),
                                 TextStart(m_Rtl) | TextMiddle | TextEllipsis);
        else
            context.Painter.Text(m_Cue, text, LIBER_TYPE_BODY, tokens.Color(LIBER_COLOR_TEXT3),
                                 TextStart(m_Rtl) | TextMiddle | TextEllipsis);
    }

private:
    WCHAR m_Query[64];
    WCHAR m_Cue[96];
    BOOL m_Rtl;
};

class CStartFooter : public Panel
{
public:
    CStartFooter()
    {
        Thickness pad = { 40, (LIBER_START_FOOTER_H - 44) / 2, 40, (LIBER_START_FOOTER_H - 44) / 2 };
        SetPadding(pad);
        SetSize(-1, LIBER_START_FOOTER_H);
    }

protected:
    void PaintOverride(PaintContext &context)
    {
        RectF rc = ToRectF(Bounds());
        RectF flyout = Parent() ? ToRectF(Parent()->Bounds()) : rc;

        context.Painter.PushClip(flyout, (float)LIBER_RADIUS_FLYOUT);
        context.Painter.FillRect(rc, context.Tokens.Color(LIBER_COLOR_FILL_SUBTLE_HOVER));
        RectF divider = { rc.X, rc.Y, rc.Width, 1.0f };
        context.Painter.FillRect(divider, context.Tokens.Color(LIBER_COLOR_STROKE_DIVIDER));
        context.Painter.PopClip();
    }
};

class CUserButton : public Control
{
public:
    CUserButton(LPCWSTR name, BOOL rtl) : m_Rtl(rtl)
    {
        StringCchCopyW(m_Name, _countof(m_Name), name ? name : L"");
        SetSize(-1, 44);
    }

    void OnClick() { Raise(ControlClicked); }

protected:
    SIZE MeasureOverride(SIZE available)
    {
        LONG text = MeasureText(m_Name, LIBER_TYPE_BODY, 0.0f).cx;
        if (text <= 0)
            text = (LONG)lstrlenW(m_Name) * 8;
        SIZE size = { min(available.cx, (LONG)(6 + 32 + 12 + text + 1 + 16)), 44 };
        return size;
    }

    void PaintOverride(PaintContext &context)
    {
        RectF rc = ToRectF(Bounds());
        const ThemeTokens &tokens = context.Tokens;

        if (HasState(StateHover) || HasState(StatePressed))
            context.Painter.FillRoundRect(rc, rc.Height / 2, tokens.Color(HasState(StatePressed)
                                                                              ? LIBER_COLOR_FILL_SUBTLE_PRESSED
                                                                              : LIBER_COLOR_FILL_SUBTLE_HOVER));
        RectF avatar = Mirror(rc, { rc.X + 6.0f, rc.Y + (rc.Height - 32.0f) / 2, 32.0f, 32.0f }, m_Rtl);
        context.Painter.FillEllipse(avatar, tokens.Color(LIBER_COLOR_ACCENT_SUBTLE));
        RectF glyph = { avatar.X + 6.0f, avatar.Y + 6.0f, 20.0f, 20.0f };
        context.Painter.Icon(L"person_20_regular", glyph, tokens.Color(LIBER_COLOR_ACCENT_TEXT));
        RectF name = Mirror(rc, { rc.X + 50.0f, rc.Y, rc.Width - 60.0f, rc.Height }, m_Rtl);
        context.Painter.Text(m_Name, name, LIBER_TYPE_BODY, tokens.Color(LIBER_COLOR_TEXT1),
                             TextStart(m_Rtl) | TextMiddle | TextEllipsis);
    }

private:
    WCHAR m_Name[64];
    BOOL m_Rtl;
};

class CClassicPlace : public Control
{
public:
    CClassicPlace(LPCWSTR text, LPCWSTR icon, BOOL rtl) : m_Icon(icon), m_Rtl(rtl)
    {
        ATLASSERT(icon);
        StringCchCopyW(m_Text, _countof(m_Text), text ? text : L"");
        SetSize(-1, LIBER_CLASSIC_PLACE_H);
    }

    void OnClick() { Raise(ControlClicked); }

protected:
    void PaintOverride(PaintContext &context)
    {
        RectF rc = ToRectF(Bounds());
        const ThemeTokens &tokens = context.Tokens;

        PaintHover(this, context, rc, (float)LIBER_RADIUS_R6);
        RectF icon = { rc.X + 10.0f, rc.Y + (rc.Height - 20.0f) / 2, 20.0f, 20.0f };
        context.Painter.Icon(m_Icon, Mirror(rc, icon, m_Rtl), tokens.Color(LIBER_COLOR_TEXT1));
        RectF text = { rc.X + 40.0f, rc.Y, rc.Width - 48.0f, rc.Height };
        context.Painter.Text(m_Text, Mirror(rc, text, m_Rtl), LIBER_TYPE_BODY, tokens.Color(LIBER_COLOR_TEXT1),
                             TextStart(m_Rtl) | TextMiddle | TextEllipsis);
    }

private:
    WCHAR m_Text[128];
    LPCWSTR m_Icon;
    BOOL m_Rtl;
};

class CClassicLink : public Control
{
public:
    CClassicLink(BOOL rtl) : m_Back(FALSE), m_Shown(TRUE), m_Rtl(rtl)
    {
        SetSize(-1, LIBER_CLASSIC_PLACE_H);
    }

    void SetShown(BOOL shown)
    {
        m_Shown = shown;
        SetFocusable(shown);
        SetHitTestable(shown);
        Invalidate();
    }

    void SetBack(BOOL back)
    {
        if (m_Back == back)
            return;
        m_Back = back;
        Invalidate();
    }

    void OnClick() { Raise(ControlClicked); }

protected:
    void PaintOverride(PaintContext &context)
    {
        RectF rc = ToRectF(Bounds());
        const ThemeTokens &tokens = context.Tokens;
        BOOL pointsLeft = m_Back != m_Rtl;

        if (!m_Shown)
            return;
        PaintHover(this, context, rc, (float)LIBER_RADIUS_R6);
        RectF icon = { rc.X + 12.0f, rc.Y + (rc.Height - 16.0f) / 2, 16.0f, 16.0f };
        context.Painter.Icon(pointsLeft ? L"arrow_left_16_regular" : L"arrow_right_16_regular",
                             Mirror(rc, icon, m_Rtl), tokens.Color(LIBER_COLOR_TEXT1));
        RectF text = { rc.X + 38.0f, rc.Y, rc.Width - 46.0f, rc.Height };
        context.Painter.Text(SM2Str(m_Back ? IDS_SM2_BACK : IDS_SM2_ALLPROGRAMS), Mirror(rc, text, m_Rtl),
                             LIBER_TYPE_BODY_STRONG, tokens.Color(LIBER_COLOR_TEXT1),
                             TextStart(m_Rtl) | TextMiddle | TextEllipsis);
    }

private:
    BOOL m_Back;
    BOOL m_Shown;
    BOOL m_Rtl;
};

class CClassicSide : public Panel
{
public:
    CClassicSide(BOOL rtl) : m_Rtl(rtl)
    {
        Thickness pad = { 8, 12, 8, 12 };
        SetPadding(pad);
        SetSize(LIBER_CLASSIC_SIDE_W, -1);
    }

protected:
    void PaintOverride(PaintContext &context)
    {
        RectF rc = ToRectF(Bounds());
        RectF flyout = Parent() ? ToRectF(Parent()->Bounds()) : rc;
        RectF divider = { m_Rtl ? rc.X + rc.Width - 1.0f : rc.X, rc.Y, 1.0f, rc.Height };

        context.Painter.PushClip(flyout, (float)LIBER_RADIUS_FLYOUT);
        context.Painter.FillRect(rc, context.Tokens.Color(LIBER_COLOR_FILL_SUBTLE_HOVER));
        context.Painter.FillRect(divider, context.Tokens.Color(LIBER_COLOR_STROKE_DIVIDER));
        context.Painter.PopClip();
    }

private:
    BOOL m_Rtl;
};

class CStartSurface : public Surface
{
public:
    CStartSurface() : m_Owner(NULL), m_HiddenAt(0), m_InMenu(FALSE) {}
    class CLiberStart *m_Owner;
    ULONGLONG m_HiddenAt;
    BOOL m_InMenu;
    void Hide()
    {
        if (Window() && IsWindowVisible(Window()) && !IsClosing())
        {
            TransitionOut(24.0f, 150);
            m_HiddenAt = GetTickCount64();
        }
    }

protected:
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);
};

class CLiberStart final : public IControlListener
{
public:
    CLiberStart();
    ~CLiberStart();

    BOOL Open(const RECT *prcAnchor);
    void Reopen() { Open(&m_Anchor); }
    void Close() { m_Surface.Hide(); }
    BOOL IsOpen() const { return m_Surface.Window() && IsWindowVisible(m_Surface.Window()) && !m_Surface.IsClosing(); }
    BOOL JustClosed() const { return m_Surface.m_HiddenAt && GetTickCount64() - m_Surface.m_HiddenAt < 250; }
    void OnControlEvent(Widget *source, ControlEvent event);
    BOOL OnChar(WCHAR ch);
    BOOL OnKey(UINT vk);
    BOOL OnWheel(int delta);
    void TileMenu(SM2ITEM *item, POINT screen);
    UINT TrackMenu(const LIBER_MENU_ITEM *items, UINT count, POINT screen);

private:
    void Teardown();
    void Build();
    void BuildClassic();
    void Filter();
    void Show();
    void Place();
    void LoadRecent();
    void AddSystemApps();
    void CollectDefaultPins(CAtlArray<SM2ITEM *> &pins);
    SM2ITEM *FindApp(LPCWSTR path);
    void Activate(SM2ITEM *item);
    void ShowPowerMenu(UINT kinds);

    CStartSurface m_Surface;
    ThemeTokens m_Tokens;
    CLiberPanel *m_Root;
    CSearchBox *m_Search;
    CLiberSectionHead *m_PinnedHead;
    CLiberSectionHead *m_RecentHead;
    CClassicLink *m_AllLink;
    Label *m_NoMatch;
    CAppTile *m_Tiles[LIBER_START_TILES_MAX];
    GridPanel *m_RecentGrid;
    CRecentRow *m_Recent[LIBER_START_RECENT];
    SM2ITEM m_Tree;
    CAtlArray<SM2ITEM *> m_Apps;
    CAtlArray<SM2ITEM *> m_Shown;
    CAtlArray<int> m_ShownDepth;
    RECT m_Anchor;
    UINT m_Columns;
    UINT m_Rows;
    DWORD m_Style;
    BOOL m_Rtl;
    UINT m_SlotColumns;
    UINT m_Visible;
    UINT m_RecentCount;
    int m_Width;
    BOOL m_Loaded;
    BOOL m_AllApps;
    UINT m_Offset;
};

static CLiberStart *g_pLiberStart;

static int __cdecl CompareApps(const void *a, const void *b)
{
    return lstrcmpiW((*(SM2ITEM *const *)a)->szName, (*(SM2ITEM *const *)b)->szName);
}

static void LiberStart_SortApps(SM2ITEM **apps, SIZE_T count)
{
    if (count > 1)
        qsort(apps, count, sizeof(apps[0]), CompareApps);
}

LRESULT CStartSurface::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE)
    {
        if (!m_InMenu)
            Hide();
        return 0;
    }
    if (msg == WM_SETTINGCHANGE && lParam && !lstrcmpiW((LPCWSTR)lParam, L"LiberStart"))
    {
        if (m_Owner && m_Owner->IsOpen())
            m_Owner->Reopen();
        return 0;
    }
    if (msg == WM_CHAR && m_Owner && !Input().ConsumeActivationChar((WCHAR)wParam) && m_Owner->OnChar((WCHAR)wParam))
    {
        Render(AnimationClock::Now());
        return 0;
    }
    if (msg == WM_KEYDOWN && m_Owner && m_Owner->OnKey((UINT)wParam))
    {
        Render(AnimationClock::Now());
        return 0;
    }
    if (msg == WM_MOUSEWHEEL && m_Owner && m_Owner->OnWheel(GET_WHEEL_DELTA_WPARAM(wParam)))
    {
        Render(AnimationClock::Now());
        return 0;
    }
    return Surface::HandleMessage(msg, wParam, lParam);
}

CLiberStart::CLiberStart()
    : m_Root(NULL), m_Search(NULL), m_PinnedHead(NULL), m_RecentHead(NULL), m_AllLink(NULL), m_NoMatch(NULL),
      m_RecentGrid(NULL), m_Columns(0), m_Rows(0), m_Style(LIBER_START_STYLE_LIBER), m_Rtl(FALSE), m_SlotColumns(1),
      m_Visible(0), m_RecentCount(0), m_Width(LIBER_START_WIDTH), m_Loaded(FALSE), m_AllApps(FALSE), m_Offset(0)
{
    ZeroMemory(m_Tiles, sizeof(m_Tiles));
    ZeroMemory(m_Recent, sizeof(m_Recent));
    SetRectEmpty(&m_Anchor);
    m_Surface.m_Owner = this;
}

CLiberStart::~CLiberStart()
{
    m_Surface.SetRoot(NULL);
    m_Surface.Destroy();
    delete m_Root;
    m_Tree.Clear();
}

void CLiberStart::Teardown()
{
    m_Surface.SetRoot(NULL);
    delete m_Root;
    m_Root = NULL;
    m_Search = NULL;
    m_PinnedHead = m_RecentHead = NULL;
    m_AllLink = NULL;
    m_NoMatch = NULL;
    m_RecentGrid = NULL;
    ZeroMemory(m_Tiles, sizeof(m_Tiles));
    ZeroMemory(m_Recent, sizeof(m_Recent));
    m_Visible = m_RecentCount = 0;
}

void CLiberStart::Build()
{
    Thickness searchPad = { 8, 8, 8, 0 };
    Thickness bodyPad = { 32, 22, 32, 12 };
    StackPanel *searchRow = new StackPanel(Orientation::Vertical, 0);
    StackPanel *body = new StackPanel(Orientation::Vertical, 10);
    GridPanel *grid = new GridPanel(m_Columns, LIBER_START_GAP, LIBER_START_GAP);
    CStartFooter *footer = new CStartFooter();
    IconButton *power = new IconButton(L"power_20_regular", LIBER_CONTROL_MD);
    WCHAR szUser[257];
    DWORD cch = _countof(szUser);

    ATLASSERT(!m_Root && m_Style == LIBER_START_STYLE_LIBER);
    ATLASSERT(m_Columns >= LIBER_START_COLUMNS_MIN && m_Columns <= LIBER_START_COLUMNS_MAX);
    ATLASSERT(m_Rows >= LIBER_START_ROWS_MIN && m_Rows <= LIBER_START_ROWS_MAX);
    m_SlotColumns = m_Columns;
    m_Visible = m_Columns * m_Rows;
    m_RecentCount = LiberStart_RecentRows(m_Rows) * 2;
    m_Width = LiberStart_GridWidth(m_Columns);
    ATLASSERT(m_Visible <= LIBER_START_TILES_MAX && m_RecentCount <= LIBER_START_RECENT);

    m_Root = new CLiberPanel(Orientation::Vertical, 0, (float)LIBER_RADIUS_FLYOUT, LIBER_MATERIAL_THICK);
    searchRow->SetPadding(searchPad);
    body->SetPadding(bodyPad);
    m_Search = new CSearchBox(L"Search apps, settings and documents", m_Rtl);
    searchRow->AddChild(m_Search);

    m_PinnedHead = new CLiberSectionHead(L"Pinned", L"All apps", LST_ALL_APPS, this, m_Rtl);
    for (UINT i = 0; i < m_Visible; i++)
    {
        m_Tiles[i] = new CAppTile(FALSE, m_Rtl);
        m_Tiles[i]->SetId(LST_TILE + i);
        m_Tiles[i]->SetListener(this);
        grid->AddChild(m_Tiles[i]);
    }
    m_RecentHead = new CLiberSectionHead(L"Recommended", L"More", LST_MORE, this, m_Rtl);
    Thickness headGap = { 0, 12, 0, 0 };
    m_RecentHead->SetMargin(headGap);
    m_RecentGrid = new GridPanel(2, LIBER_START_GAP, LIBER_START_GAP);
    for (UINT i = 0; i < m_RecentCount; i++)
    {
        m_Recent[i] = new CRecentRow(m_Rtl);
        m_Recent[i]->SetId(LST_RECENT + i);
        m_Recent[i]->SetListener(this);
        m_RecentGrid->AddChild(m_Recent[i]);
    }
    body->AddChild(m_PinnedHead);
    body->AddChild(grid);
    body->AddChild(m_RecentHead);
    body->AddChild(m_RecentGrid);

    if (!GetUserNameW(szUser, &cch))
        szUser[0] = 0;
    CUserButton *user = new CUserButton(szUser, m_Rtl);
    user->SetId(LST_USER);
    user->SetListener(this);
    user->SetAlign(m_Rtl ? Align::End : Align::Start, Align::Center);
    power->SetId(LST_POWER);
    power->SetListener(this);
    power->SetAlign(m_Rtl ? Align::Start : Align::End, Align::Center);
    Panel *footerRow = new Panel();
    footerRow->SetSize(-1, 44);
    footerRow->AddChild(user);
    footerRow->AddChild(power);
    footer->AddChild(footerRow);

    m_Root->AddChild(searchRow);
    m_Root->AddChild(body);
    m_Root->AddChild(footer);
}

void CLiberStart::BuildClassic()
{
    static const struct { UINT Label; int Cmd; LPCWSTR Icon; BOOL Gap; } Places[] =
    {
        { IDS_SM2_DOCUMENTS, SM2C_DOCUMENTS, L"document_20_regular", FALSE },
        { IDS_SM2_PICTURES, SM2C_PICTURES, L"image_20_regular", FALSE },
        { IDS_SM2_MUSIC, SM2C_MUSIC, L"music_note_2_20_regular", FALSE },
        { IDS_SM2_GAMES, SM2C_GAMES, L"games_20_regular", TRUE },
        { IDS_SM2_COMPUTER, SM2C_COMPUTER, L"desktop_20_regular", FALSE },
        { IDS_SM2_SETTINGS, SM2C_CONTROL, L"settings_20_regular", TRUE },
        { IDS_SM2_DEVICES, SM2C_PRINTERS, L"print_20_regular", FALSE },
    };
    Thickness listPad = { 12, 12, 12, 12 };
    Thickness gap = { 0, 8, 0, 0 };
    StackPanel *body = new StackPanel(Orientation::Horizontal, 0);
    StackPanel *list = new StackPanel(Orientation::Vertical, 8);
    StackPanel *programs = new StackPanel(Orientation::Vertical, LIBER_START_GAP);
    CClassicSide *side = new CClassicSide(m_Rtl);
    StackPanel *places = new StackPanel(Orientation::Vertical, LIBER_START_GAP);
    WCHAR szUser[257];
    DWORD cch = _countof(szUser);

    ATLASSERT(!m_Root && m_Style == LIBER_START_STYLE_CLASSIC);
    m_SlotColumns = 1;
    m_Visible = LIBER_CLASSIC_ROWS;
    m_RecentCount = 0;
    m_Width = LIBER_CLASSIC_LIST_W + LIBER_CLASSIC_SIDE_W;

    m_Root = new CLiberPanel(Orientation::Vertical, 0, (float)LIBER_RADIUS_FLYOUT, LIBER_MATERIAL_THICK);
    list->SetPadding(listPad);
    list->SetSize(LIBER_CLASSIC_LIST_W, -1);
    programs->SetSize(-1, LIBER_CLASSIC_ROWS * LIBER_CLASSIC_ROW_H + (LIBER_CLASSIC_ROWS - 1) * LIBER_START_GAP);
    for (UINT i = 0; i < m_Visible; i++)
    {
        m_Tiles[i] = new CAppTile(TRUE, m_Rtl);
        m_Tiles[i]->SetId(LST_TILE + i);
        m_Tiles[i]->SetListener(this);
        programs->AddChild(m_Tiles[i]);
    }
    m_NoMatch = new Label(SM2Str(IDS_SM2_NOMATCH), LIBER_TYPE_BODY, LIBER_COLOR_TEXT2,
                          TextStart(m_Rtl) | TextMiddle | TextEllipsis);
    m_NoMatch->SetSize(-1, LIBER_CLASSIC_ROW_H);
    programs->AddChild(m_NoMatch);
    m_AllLink = new CClassicLink(m_Rtl);
    m_AllLink->SetId(LST_ALL_APPS);
    m_AllLink->SetListener(this);
    m_Search = new CSearchBox(SM2Str(IDS_SM2_SEARCH), m_Rtl);
    list->AddChild(programs);
    list->AddChild(m_AllLink);
    list->AddChild(m_Search);

    if (!GetUserNameW(szUser, &cch))
        szUser[0] = 0;
    CClassicPlace *user = new CClassicPlace(szUser, L"person_20_regular", m_Rtl);
    user->SetId(LST_PLACE + SM2C_PROFILE);
    user->SetListener(this);
    places->AddChild(user);
    for (UINT i = 0; i < _countof(Places); i++)
    {
        CClassicPlace *place = new CClassicPlace(SM2Str(Places[i].Label), Places[i].Icon, m_Rtl);
        place->SetId(LST_PLACE + Places[i].Cmd);
        place->SetListener(this);
        if (Places[i].Gap)
            place->SetMargin(gap);
        places->AddChild(place);
    }
    places->SetAlign(Align::Stretch, Align::Start);
    CClassicPlace *shutdown = new CClassicPlace(SM2Str(IDS_SM2_SHUTDOWN), L"power_20_regular", m_Rtl);
    shutdown->SetId(LST_SHUTDOWN);
    shutdown->SetListener(this);
    shutdown->SetAlign(Align::Stretch, Align::End);
    side->AddChild(places);
    side->AddChild(shutdown);

    body->AddChild(m_Rtl ? (Widget *)side : list);
    body->AddChild(m_Rtl ? (Widget *)list : side);
    m_Root->AddChild(body);
}

void CLiberStart::LoadRecent()
{
    LIBER_RECENT_FILE files[LIBER_START_RECENT];
    SYSTEMTIME now;
    UINT count;

    if (!m_RecentCount)
        return;
    count = LiberStart_LoadRecentFiles(files, m_RecentCount);
    ATLASSERT(count <= m_RecentCount);
    GetLocalTime(&now);
    for (UINT i = 0; i < m_RecentCount; i++)
    {
        BOOL rowUsed = (i / 2) * 2 < count;
        m_Recent[LiberStart_TileSlot(i, 2, m_Rtl)]->Set(i < count ? &files[i] : NULL, &now,
                                                         i >= count && m_Rtl && rowUsed);
    }
}

void CLiberStart::AddSystemApps()
{
    WCHAR path[MAX_PATH];
    LPCWSTR name = NULL;

    for (UINT i = 0; LiberStart_SystemApp(i, path, _countof(path), &name); i++)
    {
        BOOL present = FALSE;

        if (!path[0] || GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES)
            continue;
        for (SIZE_T j = 0; !present && j < m_Apps.GetCount(); j++)
        {
            present = !lstrcmpiW(m_Apps[j]->szPath, path) ||
                      (SM2GetTargetPath(m_Apps[j]) && !lstrcmpiW(m_Apps[j]->szTargetPath, path));
        }
        if (present)
            continue;
        SM2ITEM *item = new SM2ITEM();
        if (!item)
            continue;
        item->szName = name;
        item->szPath = path;
        m_Tree.Children.Add(item);
        m_Apps.Add(item);
    }
}

void CLiberStart::CollectDefaultPins(CAtlArray<SM2ITEM *> &pins)
{
    pins.SetCount(0);
    for (UINT rank = 0;; rank++)
    {
        BOOL more = FALSE;
        for (SIZE_T i = 0; i < m_Apps.GetCount(); i++)
        {
            LPCWSTR target = SM2GetTargetPath(m_Apps[i]) ? (LPCWSTR)m_Apps[i]->szTargetPath : (LPCWSTR)m_Apps[i]->szPath;
            UINT appRank = LiberStart_DefaultPinRank(target);
            if (appRank == rank)
                pins.Add(m_Apps[i]);
            else if (appRank != UINT_MAX && appRank > rank)
                more = TRUE;
        }
        if (!more)
            break;
    }
}

SM2ITEM *CLiberStart::FindApp(LPCWSTR path)
{
    for (SIZE_T i = 0; i < m_Apps.GetCount(); i++)
    {
        if (!lstrcmpiW(m_Apps[i]->szPath, path))
            return m_Apps[i];
    }
    return NULL;
}

void CLiberStart::Activate(SM2ITEM *item)
{
    ATLASSERT(item);
    if (!item->bFolder)
    {
        Close();
        SM2LaunchItem(item);
        return;
    }
    ATLASSERT(m_Style == LIBER_START_STYLE_CLASSIC && m_AllApps && !m_Search->Query()[0]);
    item->bExpanded = !item->bExpanded;
    Filter();
    m_Surface.Render(AnimationClock::Now());
}

void CLiberStart::Filter()
{
    LPCWSTR query = m_Search->Query();
    static WCHAR s_Pins[LIBER_START_PIN_CHARS];
    UINT pinCount = 0;

    m_Shown.SetCount(0);
    m_ShownDepth.SetCount(0);
    if (!query[0] && m_AllApps && m_Style == LIBER_START_STYLE_CLASSIC)
    {
        SM2BuildVisibleTree(&m_Tree, 0, m_Shown, m_ShownDepth);
    }
    else if (!query[0] && !m_AllApps)
    {
        if (!LiberStart_LoadPins(s_Pins, _countof(s_Pins), &pinCount))
        {
            CollectDefaultPins(m_Shown);
        }
        else
        {
            for (LPCWSTR pin = s_Pins; *pin; pin += lstrlenW(pin) + 1)
            {
                SM2ITEM *item = FindApp(pin);
                if (item)
                    m_Shown.Add(item);
            }
        }
    }
    else
    {
        for (SIZE_T i = 0; i < m_Apps.GetCount(); i++)
        {
            if (LiberStart_Matches(m_Apps[i]->szName, query))
                m_Shown.Add(m_Apps[i]);
        }
    }
    Show();
}

void CLiberStart::Show()
{
    UINT count = (UINT)m_Shown.GetCount(), shown;
    BOOL searching = m_Search->Query()[0] != 0;

    ATLASSERT(m_Visible > 0 && m_Visible % m_SlotColumns == 0);
    ATLASSERT(m_ShownDepth.GetCount() == 0 || m_ShownDepth.GetCount() == count);
    ATLASSERT(m_ShownDepth.GetCount() == 0 || m_SlotColumns == 1);
    m_Offset = LiberStart_ScrollOffset(m_Offset, count, m_SlotColumns, m_Visible, 0);
    ATLASSERT(m_Offset % m_SlotColumns == 0 && (m_Offset == 0 || m_Offset < count));
    shown = count > m_Offset ? min(m_Visible, count - m_Offset) : 0;
    for (UINT k = 0; k < m_Visible; k++)
    {
        UINT slot = LiberStart_TileSlot(k, m_SlotColumns, m_Rtl);
        BOOL rowUsed = (k / m_SlotColumns) * m_SlotColumns < shown;

        ATLASSERT(slot < m_Visible && m_Tiles[slot]);
        m_Tiles[slot]->SetItem(k < shown ? m_Shown[m_Offset + k] : NULL, k >= shown && m_Rtl && rowUsed,
                               k < shown && m_ShownDepth.GetCount() ? m_ShownDepth[m_Offset + k] : -1);
    }
    if (m_Style == LIBER_START_STYLE_CLASSIC)
    {
        m_AllLink->SetBack(m_AllApps);
        m_AllLink->SetShown(!searching);
        m_NoMatch->SetVisible(searching && count == 0);
    }
    else
    {
        m_PinnedHead->SetTitle(searching ? (count ? L"Best matches" : L"No apps match")
                                         : m_AllApps ? L"All apps" : L"Pinned");
        m_PinnedHead->SetAction(searching ? NULL : m_AllApps ? L"Back" : L"All apps");
        m_RecentHead->SetVisible(!searching && !m_AllApps && m_RecentCount);
        m_RecentGrid->SetVisible(!searching && !m_AllApps && m_RecentCount);
    }
    Place();
    m_Surface.RequestLayout();
    m_Surface.InvalidateRect(m_Root->Bounds());
}

void CLiberStart::Place()
{
    SIZE available = { m_Width, LayoutInfinite };
    SIZE size = m_Root->Measure(available);
    UINT dpi = m_Surface.Dpi();
    POINT pt;

    LiberShell_PlaceFlyout(&m_Anchor, ScaleToDpi(m_Width, dpi), ScaleToDpi(size.cy, dpi),
                           LiberShell_StartFlyoutPlace(LiberExperience_Placement()), &pt);
    m_Surface.SetPosition(pt.x, pt.y, m_Width, size.cy);
}

BOOL CLiberStart::OnChar(WCHAR ch)
{
    if (ch == L'\b')
    {
        if (!m_Search->Backspace())
            return FALSE;
    }
    else if (ch >= L' ')
    {
        if (!m_Search->Append(ch))
            return FALSE;
    }
    else
    {
        return FALSE;
    }
    m_Offset = 0;
    Filter();
    return TRUE;
}

BOOL CLiberStart::OnKey(UINT vk)
{
    if (vk == VK_ESCAPE)
    {
        if (m_Search->Query()[0])
        {
            m_Search->Clear();
            m_Offset = 0;
            Filter();
        }
        else if (m_AllApps)
        {
            m_AllApps = FALSE;
            m_Offset = 0;
            Filter();
        }
        else
        {
            Close();
        }
        return TRUE;
    }
    if (vk == VK_RETURN && !m_Surface.Input().Focus() && m_Offset < m_Shown.GetCount())
    {
        Activate(m_Shown[m_Offset]);
        return TRUE;
    }
    return FALSE;
}

BOOL CLiberStart::OnWheel(int delta)
{
    int step = m_Style == LIBER_START_STYLE_CLASSIC ? LIBER_CLASSIC_SCROLL : 1;
    UINT offset = LiberStart_ScrollOffset(m_Offset, (UINT)m_Shown.GetCount(), m_SlotColumns, m_Visible,
                                          delta < 0 ? step : -step);

    if (offset == m_Offset)
        return FALSE;
    m_Offset = offset;
    Show();
    return TRUE;
}

BOOL CLiberStart::Open(const RECT *prcAnchor)
{
    UINT columns, rows;
    DWORD style = LiberExperience_StartStyle();
    BOOL rtl = (LiberExperience_Placement() & LIBER_PLACEMENT_RTL) != 0;

    ATLASSERT(prcAnchor);
    LiberExperience_StartGrid(&columns, &rows);
    if (!m_Surface.Window())
    {
        if (!m_Surface.Create(NULL, L"Liber Start", WS_EX_TOPMOST | WS_EX_TOOLWINDOW))
            return FALSE;
        m_Surface.SetInputShape((float)LIBER_RADIUS_FLYOUT);
        m_Surface.SetElevation(LIBER_ELEVATION_E32, (float)LIBER_RADIUS_FLYOUT);
    }
    if (!m_Root || columns != m_Columns || rows != m_Rows || style != m_Style || rtl != m_Rtl)
    {
        Teardown();
        m_Columns = columns;
        m_Rows = rows;
        m_Style = style;
        m_Rtl = rtl;
        if (style == LIBER_START_STYLE_CLASSIC)
            BuildClassic();
        else
            Build();
        m_Surface.SetRoot(m_Root);
    }
    ATLASSERT(m_Root && m_Search && m_Visible > 0);
    m_Anchor = *prcAnchor;
    if (!m_Loaded)
    {
        SM2BuildTree(&m_Tree);
        m_Apps.SetCount(0);
        SM2FlattenTree(&m_Tree, m_Apps);
        AddSystemApps();
        SM2SortTree(&m_Tree);
        LiberStart_SortApps(m_Apps.GetData(), m_Apps.GetCount());
        m_Loaded = TRUE;
    }

    m_Search->Clear();
    m_AllApps = FALSE;
    m_Offset = 0;
    m_Surface.Input().SetFocus(NULL);
    LiberShell_BuildTokens(&m_Tokens);
    LiberShell_ApplyFont(&m_Surface);
    m_Surface.SetTokens(&m_Tokens);
    LiberShell_ApplyMaterial(&m_Surface, &m_Tokens, LIBER_MATERIAL_THICK, (float)LIBER_RADIUS_FLYOUT);
    LoadRecent();
    Filter();
    LiberShell_SampleBackdrop(&m_Surface, &m_Tokens, FALSE);
    m_Surface.RequestLayout();
    m_Surface.Render(AnimationClock::Now());
    ShowWindow(m_Surface.Window(), SW_SHOW);
    m_Surface.TransitionIn(32.0f, 300);
    SetForegroundWindow(m_Surface.Window());
    return TRUE;
}

UINT CLiberStart::TrackMenu(const LIBER_MENU_ITEM *items, UINT count, POINT screen)
{
    UINT cmd;

    m_Surface.m_InMenu = TRUE;
    cmd = LiberMenu_Track(items, count, screen);
    m_Surface.m_InMenu = FALSE;
    if (IsOpen())
    {
        POINT outside;
        RECT rc;
        if (!cmd && LiberMenu_DismissedOutside(&outside) && GetWindowRect(m_Surface.Window(), &rc) &&
            !PtInRect(&rc, outside))
        {
            Close();
        }
        else
        {
            SetForegroundWindow(m_Surface.Window());
        }
    }
    return cmd;
}

void CLiberStart::ShowPowerMenu(UINT kinds)
{
    static const struct { INT Cmd; LPCWSTR Text; LPCWSTR Icon; BOOL User; } Items[] =
    {
        { SM2F_LOCK, L"Lock", L"lock_closed_16_regular", TRUE },
        { SM2F_LOGOFF, L"Sign out", L"person_16_regular", TRUE },
        { SM2F_SLEEP, L"Sleep", L"weather_moon_16_regular", FALSE },
        { SM2F_HIBERNATE, L"Hibernate", L"history_16_regular", FALSE },
        { SM2F_RESTART, L"Restart", L"arrow_counterclockwise_16_regular", FALSE },
        { SM2F_SHUTDOWN, L"Shut down", L"power_20_regular", FALSE },
    };
    LIBER_MENU_ITEM menu[_countof(Items) + 1];
    UINT count = 0, added = 0;
    BOOL lastUser = FALSE;
    POINT pt;

    ATLASSERT(kinds && (kinds & ~(LIBER_POWER_USER | LIBER_POWER_SYSTEM)) == 0);
    ZeroMemory(menu, sizeof(menu));
    for (UINT i = 0; i < _countof(Items); i++)
    {
        if (!(kinds & (Items[i].User ? LIBER_POWER_USER : LIBER_POWER_SYSTEM)) ||
            !StartMenu2_IsPowerCommandAllowed(Items[i].Cmd))
        {
            continue;
        }
        if (added && Items[i].User != lastUser)
            menu[count++].Separator = TRUE;
        menu[count].Id = (UINT)Items[i].Cmd;
        menu[count].Text = Items[i].Text;
        menu[count].Icon = Items[i].Icon;
        count++;
        added++;
        lastUser = Items[i].User;
    }
    ATLASSERT(count <= _countof(menu));
    GetCursorPos(&pt);
    INT cmd = (INT)TrackMenu(menu, count, pt);
    if (cmd > 0)
    {
        Close();
        StartMenu2_DoPowerCommand(NULL, cmd);
    }
}

void CLiberStart::TileMenu(SM2ITEM *item, POINT screen)
{
    static WCHAR s_Pins[LIBER_START_PIN_CHARS];
    UINT pinCount = 0;
    BOOL hasPins = LiberStart_LoadPins(s_Pins, _countof(s_Pins), &pinCount);
    BOOL isPinned;

    if (!hasPins)
    {
        CAtlArray<SM2ITEM *> defaults;
        LPWSTR out = s_Pins;
        SIZE_T left = _countof(s_Pins) - 1;

        CollectDefaultPins(defaults);
        for (SIZE_T i = 0; i < defaults.GetCount(); i++)
        {
            SIZE_T len = (SIZE_T)defaults[i]->szPath.GetLength() + 1;
            if (len > left)
                break;
            CopyMemory(out, (LPCWSTR)defaults[i]->szPath, len * sizeof(WCHAR));
            out += len;
            left -= len;
        }
        *out = 0;
    }
    isPinned = LiberStart_IsPinned(s_Pins, item->szPath);
    LIBER_MENU_ITEM menu[] = {
        { isPinned ? (UINT)LSM_UNPIN_START : (UINT)LSM_PIN_START, isPinned ? L"Unpin from Start" : L"Pin to Start",
          L"pin_16_regular", NULL, FALSE, FALSE },
        { LSM_PIN_TASKBAR, L"Pin to taskbar", L"panel_bottom_20_regular", NULL, FALSE,
          TaskbarPin_IsDisabled() || !TaskbarPin_IsPinnable(item->szPath) },
        { 0, NULL, NULL, NULL, TRUE, FALSE },
        { LSM_OPEN_LOCATION, L"Open file location", L"folder_open_16_regular", NULL, FALSE, FALSE },
    };
    switch (TrackMenu(menu, _countof(menu), screen))
    {
        case LSM_PIN_START:
        case LSM_UNPIN_START:
            LiberStart_SetPinned(s_Pins, item->szPath, !isPinned);
            Filter();
            m_Surface.Render(AnimationClock::Now());
            break;
        case LSM_PIN_TASKBAR:
            TaskbarPin_Create(item->szPath);
            break;
        case LSM_OPEN_LOCATION:
        {
            WCHAR szArgs[MAX_PATH + 16];
            Close();
            StringCchPrintfW(szArgs, _countof(szArgs), L"/select,\"%s\"", (LPCWSTR)item->szPath);
            ShellExecuteW(NULL, NULL, L"explorer.exe", szArgs, NULL, SW_SHOWNORMAL);
            break;
        }
    }
}

static void LiberStart_TileMenu(SM2ITEM *item, POINT screen)
{
    if (g_pLiberStart && item)
        g_pLiberStart->TileMenu(item, screen);
}

void CLiberStart::OnControlEvent(Widget *source, ControlEvent event)
{
    Control *control = static_cast<Control *>(source);
    UINT id = control->Id();

    UNREFERENCED_PARAMETER(event);
    switch (id)
    {
        case LST_POWER:
            ShowPowerMenu(LIBER_POWER_SYSTEM);
            return;
        case LST_SHUTDOWN:
            ShowPowerMenu(LIBER_POWER_USER | LIBER_POWER_SYSTEM);
            return;
        case LST_ALL_APPS:
            m_AllApps = !m_AllApps;
            m_Offset = 0;
            Filter();
            m_Surface.Render(AnimationClock::Now());
            return;
        case LST_MORE:
            Close();
            SM2OpenCsidlFolder(CSIDL_RECENT);
            return;
        case LST_USER:
            ShowPowerMenu(LIBER_POWER_USER);
            return;
    }
    if (id >= LST_TILE && id < LST_TILE + m_Visible)
    {
        SM2ITEM *item = m_Tiles[id - LST_TILE]->Item();
        if (item)
            Activate(item);
    }
    else if (id >= LST_RECENT && id < LST_RECENT + m_RecentCount)
    {
        LPCWSTR path = m_Recent[id - LST_RECENT]->Path();
        if (path[0])
        {
            Close();
            ShellExecuteW(NULL, NULL, path, NULL, NULL, SW_SHOWNORMAL);
        }
    }
    else if (id >= LST_PLACE && id < LST_PLACE + SM2C_GAP)
    {
        Close();
        SM2ExecRightCmd((int)(id - LST_PLACE));
    }
}

VOID LiberStart_Toggle(IN const RECT *prcAnchor)
{
    if (!g_pLiberStart)
        g_pLiberStart = new CLiberStart();
    if (!g_pLiberStart)
        return;
    if (g_pLiberStart->IsOpen())
        g_pLiberStart->Close();
    else if (!g_pLiberStart->JustClosed())
        g_pLiberStart->Open(prcAnchor);
}

BOOL LiberStart_IsOpen(VOID)
{
    return g_pLiberStart && g_pLiberStart->IsOpen();
}

VOID LiberStart_Destroy(VOID)
{
    delete g_pLiberStart;
    g_pLiberStart = NULL;
}

#include "ui/themed_controls.hpp"
#include "ui/dpi.hpp"
#include <commctrl.h>
#include <uxtheme.h>
#include <algorithm>
#include <string>
#include <vector>

namespace keythock {
namespace {
constexpr UINT_PTR subclass_id = 0x4b54484d;

int scale(HWND window, int logical) {
    return MulDiv(logical, window_dpi(window), 96);
}

void fill(HDC dc, const RECT& rect, COLORREF color) {
    const auto old = SetDCBrushColor(dc, color);
    FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    SetDCBrushColor(dc,old);
}
void frame(HDC dc, const RECT& rect, COLORREF color) {
    const auto old = SetDCBrushColor(dc, color);
    FrameRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    SetDCBrushColor(dc,old);
}
void arrow(HDC dc, int x, int y, int size, bool vertical, int direction, COLORREF ink) {
    const int half = (size+1)/2;
    POINT points[]{{-size,-half*direction},{size,-half*direction},{0,half*direction}};
    for(auto& p:points) {
        if(!vertical)std::swap(p.x,p.y);
        p.x+=x;p.y+=y;
    }
    const int saved=SaveDC(dc);
    SelectObject(dc,GetStockObject(DC_BRUSH));
    SelectObject(dc,GetStockObject(NULL_PEN));
    SetDCBrushColor(dc,ink);
    Polygon(dc,points,3);
    RestoreDC(dc,saved);
}

void check_mark(HDC dc, RECT box, const VisualTheme& theme, bool checked,
                bool radio, bool enabled, COLORREF surface) {
    const int saved=SaveDC(dc);
    SelectObject(dc,GetStockObject(DC_BRUSH));
    SelectObject(dc,GetStockObject(DC_PEN));
    SetDCBrushColor(dc,surface);
    SetDCPenColor(dc,enabled?theme.control_border:theme.control_disabled);
    if(radio)Ellipse(dc,box.left,box.top,box.right,box.bottom);
    else Rectangle(dc,box.left,box.top,box.right,box.bottom);
    if(checked) {
        const int size=box.right-box.left;
        const auto ink=enabled?theme.selection:theme.control_disabled;
        if(radio){
            const int inset=std::max(2,size/4);
            InflateRect(&box,-inset,-inset);
            SetDCBrushColor(dc,ink);
            SetDCPenColor(dc,ink);
            Ellipse(dc,box.left,box.top,box.right,box.bottom);
        } else {
            const auto pen=CreatePen(PS_SOLID,std::max(2,size/7),ink);
            const auto old=SelectObject(dc,pen);
            MoveToEx(dc,box.left+size/5,box.top+size/2,nullptr);
            LineTo(dc,box.left+size*2/5,box.top+size*3/4);
            LineTo(dc,box.left+size*4/5,box.top+size/4);
            SelectObject(dc,old);
            DeleteObject(pen);
        }
    }
    RestoreDC(dc,saved);
}

std::wstring caption(HWND window) {
    const int length=std::clamp(GetWindowTextLengthW(window),0,4096);
    std::wstring result(static_cast<std::size_t>(length)+1,L'\0');
    const int copied=GetWindowTextW(window,result.data(),length+1);
    result.resize(static_cast<std::size_t>(std::max(copied,0)));
    return result;
}
bool hovering(HWND window) {
    POINT point{};
    RECT rect{};
    if(!GetCursorPos(&point) || !GetClientRect(window,&rect))return false;
    ScreenToClient(window,&point);
    return PtInRect(&rect,point)!=FALSE;
}
void draw_button(HWND window,HDC dc,const VisualTheme& theme,const RECT& bounds) {
    const auto style=static_cast<DWORD>(GetWindowLongPtrW(window,GWL_STYLE))&BS_TYPEMASK;
    const bool enabled=IsWindowEnabled(window)!=FALSE;
    const auto state=static_cast<UINT>(SendMessageW(window,BM_GETSTATE,0,0));
    const bool pressed=(state&BST_PUSHED)!=0;
    const bool radio=style==BS_RADIOBUTTON||style==BS_AUTORADIOBUTTON;
    const bool check=radio||style==BS_CHECKBOX||style==BS_AUTOCHECKBOX;
    const bool group=style==BS_GROUPBOX;
    const auto ink=enabled?theme.control_foreground:theme.control_disabled;
    const auto surface=!enabled?theme.control_background:pressed?theme.control_active:
        hovering(window)?theme.control_hover:theme.control_background;
    const auto font=reinterpret_cast<HFONT>(SendMessageW(window,WM_GETFONT,0,0));
    if(font)SelectObject(dc,font);
    const auto label=caption(window);
    const int gap=scale(window,4);
    const int height=bounds.bottom-bounds.top;
    RECT text=bounds;
    if(check){
        fill(dc,bounds,theme.background);
        const int mark=std::min(height-2,scale(window,16));
        RECT box{2,(height-mark)/2,2+mark,(height-mark)/2+mark};
        check_mark(dc,box,theme,SendMessageW(window,BM_GETCHECK,0,0)==BST_CHECKED,radio,enabled,surface);
        text.left=box.right+gap;
    } else if(group) {
        fill(dc,bounds,theme.background);
        RECT extent{};
        DrawTextW(dc,label.c_str(),-1,&extent,DT_CALCRECT|DT_SINGLELINE|DT_NOPREFIX);
        RECT border=bounds;
        border.top+=extent.bottom/2;
        frame(dc,border,theme.control_border);
        text.left+=gap*2;
        text.bottom=text.top+extent.bottom;
        text.right=std::min(bounds.right,text.left+extent.right);
        RECT behind=text;
        InflateRect(&behind,gap,0);
        fill(dc,behind,theme.background);
    } else {
        fill(dc,bounds,surface);
        frame(dc,bounds,style==BS_DEFPUSHBUTTON && enabled?theme.selection:theme.control_border);
        InflateRect(&text,-gap,0);
    }
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,ink);
    UINT flags=DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX;
    flags|=check||group?DT_LEFT:DT_CENTER;
    DrawTextW(dc,label.c_str(),static_cast<int>(label.size()),&text,flags);
    if(GetFocus()==window && !group){
        RECT focus=bounds;
        if(check){
            RECT extent{};
            DrawTextW(dc,label.c_str(),-1,&extent,DT_CALCRECT|DT_SINGLELINE|DT_NOPREFIX);
            focus.left=text.left-2;
            focus.right=std::min(bounds.right,text.left+extent.right+gap);
        } else InflateRect(&focus,-2,-2);
        frame(dc,focus,theme.selection);
    }
}
void draw_combo(HWND window,HDC dc,const VisualTheme& theme,const RECT& bounds) {
    const bool enabled=IsWindowEnabled(window)!=FALSE;
    const bool open=SendMessageW(window,CB_GETDROPPEDSTATE,0,0)!=FALSE;
    const auto ink=enabled?theme.control_foreground:theme.control_disabled;
    fill(dc,bounds,open?theme.control_active:hovering(window)&&enabled?theme.control_hover:theme.control_background);
    frame(dc,bounds,theme.control_border);
    const int button=scale(window,22);
    RECT text=bounds;text.left+=scale(window,5);text.right-=button;
    const auto font=reinterpret_cast<HFONT>(SendMessageW(window,WM_GETFONT,0,0));
    if(font)SelectObject(dc,font);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,ink);
    const auto label=caption(window);
    DrawTextW(dc,label.c_str(),static_cast<int>(label.size()),&text,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    arrow(dc,bounds.right-button/2,(bounds.top+bounds.bottom)/2,scale(window,4),true,open?-1:1,ink);
    if(GetFocus()==window){RECT focus=bounds;InflateRect(&focus,-3,-3);DrawFocusRect(dc,&focus);}
}
void draw_listbox(HWND window,HDC dc,const VisualTheme& theme,const RECT& bounds) {
    fill(dc,bounds,theme.control_background);
    const auto count=static_cast<int>(SendMessageW(window,LB_GETCOUNT,0,0));
    const auto first=static_cast<int>(SendMessageW(window,LB_GETTOPINDEX,0,0));
    const auto selected=static_cast<int>(SendMessageW(window,LB_GETCURSEL,0,0));
    const auto font=reinterpret_cast<HFONT>(SendMessageW(window,WM_GETFONT,0,0));
    if(font)SelectObject(dc,font);
    SetBkMode(dc,TRANSPARENT);
    for(int index=std::max(first,0);index<count;++index){
        RECT item{};
        if(SendMessageW(window,LB_GETITEMRECT,index,reinterpret_cast<LPARAM>(&item))==LB_ERR || item.top>=bounds.bottom)break;
        const bool active=index==selected;
        fill(dc,item,active?theme.selection:theme.control_background);
        SetTextColor(dc,!IsWindowEnabled(window)?theme.control_disabled:active?theme.selection_foreground:theme.control_foreground);
        const auto length=static_cast<int>(SendMessageW(window,LB_GETTEXTLEN,index,0));
        if(length>=0 && length<=4096){
            std::vector<wchar_t> text(static_cast<std::size_t>(length)+1);
            SendMessageW(window,LB_GETTEXT,index,reinterpret_cast<LPARAM>(text.data()));
            item.left+=scale(window,4);item.right-=2;
            DrawTextW(dc,text.data(),length,&item,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
        }
        if(active && GetFocus()==window)DrawFocusRect(dc,&item);
    }
}
void draw_slider(HWND window,HDC dc,const VisualTheme& theme,const RECT& bounds) {
    fill(dc,bounds,theme.background);
    const bool enabled=IsWindowEnabled(window)!=FALSE;
    // Read the native thumb and channel so pointer hit testing matches the painted slider.
    RECT thumb{},channel{};
    SendMessageW(window,TBM_GETTHUMBRECT,0,reinterpret_cast<LPARAM>(&thumb));
    SendMessageW(window,TBM_GETCHANNELRECT,0,reinterpret_cast<LPARAM>(&channel));
    const int middle=(thumb.top+thumb.bottom)/2;
    const int center=(thumb.left+thumb.right)/2;
    const int half=scale(window,2);
    RECT track{channel.left,middle-half,channel.right,middle+half};
    fill(dc,track,theme.control_border);
    RECT progress{track.left,track.top,center,track.bottom};
    fill(dc,progress,enabled?theme.selection:theme.control_disabled);
    const auto surface=GetCapture()==window?theme.selection:hovering(window)?theme.control_hover:theme.control_active;
    fill(dc,thumb,enabled?surface:theme.control_background);
    frame(dc,thumb,enabled?theme.control_border:theme.control_disabled);
    if(GetFocus()==window){RECT focus=bounds;InflateRect(&focus,-1,-1);DrawFocusRect(dc,&focus);}
}

LRESULT CALLBACK control_proc(HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data) {
    const auto* theme=reinterpret_cast<const VisualTheme*>(data);
    if(message==WM_NCDESTROY){RemoveWindowSubclass(window,control_proc,id);return DefSubclassProc(window,message,w,l);}
    if(!theme->custom_controls){
        // A native group box is transparent. Its parent uses WS_CLIPCHILDREN,
        // so the previous theme would otherwise remain visible behind the label.
        if(message==WM_ERASEBKGND){
            RECT bounds{};GetClientRect(window,&bounds);
            fill(reinterpret_cast<HDC>(w),bounds,theme->background);
            return 1;
        }
        return DefSubclassProc(window,message,w,l);
    }
    if(message==WM_ERASEBKGND)return 1;
    if(message==WM_PAINT || message==WM_PRINTCLIENT){
        wchar_t name[32]{};GetClassNameW(window,name,ARRAYSIZE(name));
        PAINTSTRUCT paint{};
        const auto dc=message==WM_PAINT?BeginPaint(window,&paint):reinterpret_cast<HDC>(w);
        const int saved=SaveDC(dc);
        RECT bounds{};GetClientRect(window,&bounds);
        if(_wcsicmp(name,L"Button")==0)draw_button(window,dc,*theme,bounds);
        else if(_wcsicmp(name,L"ComboBox")==0)draw_combo(window,dc,*theme,bounds);
        else if(_wcsicmp(name,L"ListBox")==0 || _wcsicmp(name,L"ComboLBox")==0)draw_listbox(window,dc,*theme,bounds);
        else if(_wcsicmp(name,TRACKBAR_CLASSW)==0)draw_slider(window,dc,*theme,bounds);
        RestoreDC(dc,saved);
        if(message==WM_PAINT)EndPaint(window,&paint);
        return 0;
    }
    if(message==WM_MOUSEMOVE){
        TRACKMOUSEEVENT track{sizeof(track),TME_QUERY,window,0};
        TrackMouseEvent(&track);
        if(!(track.dwFlags&TME_LEAVE)){
            track={sizeof(track),TME_LEAVE,window,0};
            TrackMouseEvent(&track);
            InvalidateRect(window,nullptr,FALSE);
        }
    }
    const auto result=DefSubclassProc(window,message,w,l);
    if(!IsWindow(window))return result;
    switch(message){
    case WM_MOUSELEAVE:case WM_LBUTTONDOWN:case WM_LBUTTONUP:case WM_CAPTURECHANGED:
    case WM_SETFOCUS:case WM_KILLFOCUS:case WM_ENABLE:case WM_SETTEXT:case WM_SETFONT:
    case WM_KEYDOWN:case WM_KEYUP:case CB_SHOWDROPDOWN:case WM_VSCROLL:case WM_MOUSEWHEEL:case LB_SETCURSEL:case LB_SETSEL:case BM_SETCHECK:case BM_SETSTATE:case CB_SETCURSEL:case TBM_SETPOS:
        InvalidateRect(window,nullptr,FALSE);break;
    }
    return result;
}
// Let USER32 handle non-client hit testing, scrolling and capture. Only replace
// the visible scrollbar surface, using its actual screen coordinates.
void draw_scrollbar(HWND window, HDC dc, const RECT& screen, bool vertical, const VisualTheme& theme) {
    SCROLLBARINFO info{sizeof(info)};
    if(!GetScrollBarInfo(window,vertical?OBJID_VSCROLL:OBJID_HSCROLL,&info) ||
       (info.rgstate[0]&(STATE_SYSTEM_INVISIBLE|STATE_SYSTEM_OFFSCREEN)))return;
    RECT bar=info.rcScrollBar;
    OffsetRect(&bar,-screen.left,-screen.top);
    // The reported width is sometimes a system-DPI value on a secondary monitor.
    // Use the actual gap between the client and the window edge for the cross axis.
    POINT client{};
    ClientToScreen(window,&client);
    client.x-=screen.left;client.y-=screen.top;
    RECT area{};
    GetClientRect(window,&area);
    if(vertical && !(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_LEFTSCROLLBAR)){
        bar.left=client.x+area.right;
        bar.right=screen.right-screen.left-client.x;
    }else if(!vertical){
        bar.top=client.y+area.bottom;
        bar.bottom=screen.bottom-screen.top-client.y;
    }
    const int length=vertical?bar.bottom-bar.top:bar.right-bar.left;
    const int thickness=vertical?bar.right-bar.left:bar.bottom-bar.top;
    const int button=std::min(info.dxyLineButton,length/2);
    if(button<=0||thickness<=0)return;
    fill(dc,bar,theme.control_background);
    const auto segment=[&](int begin,int end){
        if(vertical)return RECT{bar.left,bar.top+begin,bar.right,bar.top+end};
        return RECT{bar.left+begin,bar.top,bar.left+end,bar.bottom};
    };
    POINT mouse{};
    GetCursorPos(&mouse);mouse.x-=screen.left;mouse.y-=screen.top;
    for(int index:{1,5}){
        const auto bounds=index==1?segment(0,button):segment(length-button,length);
        const bool disabled=(info.rgstate[index]&STATE_SYSTEM_UNAVAILABLE)!=0;
        if(!disabled && (info.rgstate[index]&STATE_SYSTEM_PRESSED))fill(dc,bounds,theme.control_active);
        else if(!disabled && PtInRect(&bounds,mouse))fill(dc,bounds,theme.control_hover);
        arrow(dc,(bounds.left+bounds.right)/2,(bounds.top+bounds.bottom)/2,std::max(2,thickness/4),
            vertical,index==1?-1:1,disabled?theme.control_disabled:theme.control_foreground);
    }
    if(info.xyThumbBottom>info.xyThumbTop){
        RECT thumb=segment(info.xyThumbTop,info.xyThumbBottom);
        const int pad=std::max(1,thickness/7);
        InflateRect(&thumb,-pad,-pad);
        fill(dc,thumb,PtInRect(&thumb,mouse)?theme.selection:theme.control_border);
    }
}

void draw_frame(HWND window, const VisualTheme& theme) {
    const auto style=GetWindowLongPtrW(window,GWL_STYLE);
    if(!(style&(WS_BORDER|WS_VSCROLL|WS_HSCROLL)) || !IsWindowVisible(window))return;
    RECT screen{};
    if(!GetWindowRect(window,&screen))return;
    const auto dc=GetWindowDC(window);
    if(!dc)return;
    if(style&WS_BORDER){
        RECT bounds{0,0,screen.right-screen.left,screen.bottom-screen.top};
        frame(dc,bounds,GetFocus()==window?theme.selection:theme.control_border);
    }
    if((style&WS_VSCROLL) && (style&WS_HSCROLL)){
        RECT bounds{};
        GetClientRect(window,&bounds);
        POINT origin{};
        ClientToScreen(window,&origin);
        origin.x-=screen.left;origin.y-=screen.top;
        fill(dc,{origin.x+bounds.right,origin.y+bounds.bottom,screen.right-screen.left-origin.x,
            screen.bottom-screen.top-origin.y},theme.control_background);
    }
    if(style&WS_VSCROLL)draw_scrollbar(window,dc,screen,true,theme);
    if(style&WS_HSCROLL)draw_scrollbar(window,dc,screen,false,theme);
    ReleaseDC(window,dc);
}

void draw_edit_hint(HWND window,const VisualTheme& theme) {
    wchar_t cue[256]{};
    if(GetFocus()==window || GetWindowTextLengthW(window)!=0 ||
       !SendMessageW(window,EM_GETCUEBANNER,reinterpret_cast<WPARAM>(cue),ARRAYSIZE(cue)) || !cue[0])return;
    RECT rect{};
    SendMessageW(window,EM_GETRECT,0,reinterpret_cast<LPARAM>(&rect));
    const auto dc=GetDC(window);
    if(!dc)return;
    const auto saved=SaveDC(dc);
    const auto font=reinterpret_cast<HFONT>(SendMessageW(window,WM_GETFONT,0,0));
    if(font)SelectObject(dc,font);
    fill(dc,rect,theme.control_background);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,theme.control_disabled);
    DrawTextW(dc,cue,-1,&rect,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
    RestoreDC(dc,saved);
    ReleaseDC(window,dc);
}

LRESULT CALLBACK frame_proc(HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data) {
    if(message==WM_NCDESTROY) {
        RemoveWindowSubclass(window,frame_proc,id);
        return DefSubclassProc(window,message,w,l);
    }
    const auto result=DefSubclassProc(window,message,w,l);
    const auto& theme=*reinterpret_cast<const VisualTheme*>(data);
    if(theme.custom_controls && IsWindow(window)) {
        if(message==WM_PAINT){
            wchar_t name[16]{};GetClassNameW(window,name,ARRAYSIZE(name));
            if(_wcsicmp(name,L"Edit")==0)draw_edit_hint(window,theme);
        }
        switch(message) {
        case WM_PAINT:case WM_NCPAINT:case WM_NCACTIVATE:case WM_NCMOUSEMOVE:case WM_NCMOUSELEAVE:
        case WM_SIZE:case WM_SETFOCUS:case WM_KILLFOCUS:case WM_HSCROLL:case WM_VSCROLL:
        case WM_MOUSEWHEEL:case WM_MOUSEHWHEEL:case WM_NCLBUTTONUP:
            draw_frame(window,theme);
            break;
        }
    }
    return result;
}

void apply_tooltip(HWND tooltip,const VisualTheme& theme) {
    if(!tooltip)return;
    SetWindowTheme(tooltip,theme.custom_controls?L"":nullptr,theme.custom_controls?L"":nullptr);
    SendMessageW(tooltip,TTM_SETTIPBKCOLOR,theme.custom_controls?theme.control_background:GetSysColor(COLOR_INFOBK),0);
    SendMessageW(tooltip,TTM_SETTIPTEXTCOLOR,theme.custom_controls?theme.control_foreground:GetSysColor(COLOR_INFOTEXT),0);
}

void set_subclass(HWND window,SUBCLASSPROC proc,const VisualTheme& theme) {
    if(theme.custom_controls)
        SetWindowSubclass(window,proc,subclass_id,reinterpret_cast<DWORD_PTR>(&theme));
    else
        RemoveWindowSubclass(window,proc,subclass_id);
}

BOOL CALLBACK apply_child(HWND window,LPARAM parameter) {
    const auto& theme=*reinterpret_cast<const VisualTheme*>(parameter);
    wchar_t name[32]{};GetClassNameW(window,name,ARRAYSIZE(name));
    const bool combo=_wcsicmp(name,L"ComboBox")==0;
    const bool tree=_wcsicmp(name,WC_TREEVIEWW)==0;
    const bool list=_wcsicmp(name,WC_LISTVIEWW)==0;
    const bool button=_wcsicmp(name,L"Button")==0;
    if(button && (GetWindowLongPtrW(window,GWL_STYLE)&BS_TYPEMASK)==BS_GROUPBOX)
        SetWindowSubclass(window,control_proc,subclass_id,reinterpret_cast<DWORD_PTR>(&theme));
    else if(button || combo || _wcsicmp(name,TRACKBAR_CLASSW)==0)
        set_subclass(window,control_proc,theme);
    if(combo){
        COMBOBOXINFO info{sizeof(info)};
        if(GetComboBoxInfo(window,&info) && info.hwndList){
            set_subclass(info.hwndList,control_proc,theme);
            set_subclass(info.hwndList,frame_proc,theme);
            RedrawWindow(info.hwndList,nullptr,nullptr,RDW_FRAME|RDW_ERASE|RDW_INVALIDATE);
        }
    }
    if(tree || list || _wcsicmp(name,L"Edit")==0){
        set_subclass(window,frame_proc,theme);
        SetWindowTheme(window,theme.custom_controls?L"":nullptr,theme.custom_controls?L"":nullptr);
    }
    if(list){
        ListView_SetBkColor(window,theme.custom_controls?theme.control_background:GetSysColor(COLOR_WINDOW));
        ListView_SetTextBkColor(window,theme.custom_controls?theme.control_background:GetSysColor(COLOR_WINDOW));
        ListView_SetTextColor(window,theme.custom_controls?theme.control_foreground:GetSysColor(COLOR_WINDOWTEXT));
        apply_tooltip(ListView_GetToolTips(window),theme);
    }
    if(tree){
        TreeView_SetBkColor(window,theme.custom_controls?theme.control_background:GetSysColor(COLOR_WINDOW));
        TreeView_SetTextColor(window,theme.custom_controls?theme.control_foreground:GetSysColor(COLOR_WINDOWTEXT));
        TreeView_SetLineColor(window,theme.custom_controls?theme.control_border:GetSysColor(COLOR_GRAYTEXT));
        apply_tooltip(TreeView_GetToolTips(window),theme);
    }
    return TRUE;
}
}

ControlColors::~ControlColors() {
    if(background_)DeleteObject(background_);
    if(field_)DeleteObject(field_);
}

void ControlColors::apply(HWND parent, const VisualTheme& theme, HWND tooltip) {
    const auto previous=background_,previous_field=field_;
    background_=CreateSolidBrush(theme.background);
    field_=CreateSolidBrush(theme.control_background);
    if(previous)DeleteObject(previous);
    if(previous_field)DeleteObject(previous_field);
    apply_tooltip(tooltip,theme);
    EnumChildWindows(parent,apply_child,reinterpret_cast<LPARAM>(&theme));
    RedrawWindow(parent,nullptr,nullptr,RDW_FRAME|RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
}

HBRUSH ControlColors::color(UINT message,HDC dc,HWND control,const VisualTheme& theme) const {
    if(!background_)return nullptr;
    wchar_t name[16]{};
    GetClassNameW(control,name,ARRAYSIZE(name));
    const bool field=message==WM_CTLCOLOREDIT || message==WM_CTLCOLORLISTBOX || _wcsicmp(name,L"Edit")==0;
    if(!theme.custom_controls && (field || message==WM_CTLCOLORDLG))return nullptr;
    const auto ink=field?theme.control_foreground:theme.foreground;
    SetTextColor(dc,theme.custom_controls && !IsWindowEnabled(control)?theme.control_disabled:ink);
    SetBkColor(dc,field?theme.control_background:theme.background);
    return field?field_:background_;
}

LRESULT draw_sound_item(NMLVCUSTOMDRAW& draw,const VisualTheme& theme) {
    auto& item=draw.nmcd;
    if(item.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;
    if(item.dwDrawStage!=CDDS_ITEMPREPAINT)return CDRF_DODEFAULT;
    const auto list=item.hdr.hwndFrom;
    const int index=static_cast<int>(item.dwItemSpec);
    const bool selected=(item.uItemState&CDIS_SELECTED)!=0;
    const auto dc=item.hdc;
    const auto saved=SaveDC(dc);
    RECT bounds{};
    if(!ListView_GetItemRect(list,index,&bounds,LVIR_BOUNDS)) {
        RestoreDC(dc,saved);
        return CDRF_DODEFAULT;
    }
    const auto row=bounds;
    fill(dc,bounds,selected?theme.selection:theme.control_background);
    const int mark=std::min<int>(bounds.bottom-bounds.top-2,scale(list,15));
    const int top=(bounds.top+bounds.bottom-mark)/2;
    RECT label{};
    ListView_GetItemRect(list,index,&label,LVIR_LABEL);
    const int x=std::max<int>(bounds.left+1,(bounds.left+label.left-mark)/2);
    check_mark(dc,{x,top,x+mark,top+mark},theme,ListView_GetCheckState(list,index)!=FALSE,
        false,true,theme.control_background);
    wchar_t text[1024]{};
    ListView_GetItemText(list,index,0,text,ARRAYSIZE(text));
    bounds.left=std::max<LONG>(label.left,x+mark)+scale(list,4);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,selected?theme.selection_foreground:theme.control_foreground);
    DrawTextW(dc,text,-1,&bounds,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
    if(item.uItemState&CDIS_FOCUS)DrawFocusRect(dc,&row);
    RestoreDC(dc,saved);
    return CDRF_SKIPDEFAULT;
}
}

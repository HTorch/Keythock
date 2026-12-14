#include "ui/mapping_editor.hpp"
#include "ui/localization.hpp"
#include "ui/dpi.hpp"
#include "assets/mechvibes_zip.hpp"
#include "input/key_id.hpp"
#include "input/raw_input.hpp"
#include "platform/settings.hpp"
#include <commctrl.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include <uxtheme.h>
#include <shellapi.h>
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <exception>
#include <stdexcept>

namespace keythock {
namespace {
constexpr int new_skin=101, open_skin=102, import_audio=103, rescan=104, save_skin=105, undo=106, redo=107, preview_sound=108,
    apply_sound=109, restore_default=110, keyboard_default=111, mouse_default=112, repeat_on=113, repeat_off=114,
    layout_id=115, list_id=117, press_id=118, release_id=119, repeat_id=120, preview_mute=121, preview_volume=122,
    restore_all=123, randomize=124, test_text=125, test_click=126, test_scroll=127;
constexpr UINT key_text_flags = DT_CENTER | DT_NOPREFIX;

HFONT editor_font(int pixels, const std::wstring& font) {
    return CreateFontW(-pixels,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,font.c_str());
}
std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (!count) return L"Invalid UTF-8";
    std::wstring result(count, L'\0'); MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), result.data(), count); return result;
}
std::wstring label(const std::string& id) {
    if (id.rfind("Key",0)==0 && id.size()==4) return wide(id.substr(3));
    if (id.rfind("Digit",0)==0) return wide(id.substr(5));
    if (id.rfind("Numpad",0)==0) {
        if(id=="NumpadEnter") return L"Ent";
        if(id=="NumpadDecimal") return L".";
        if(id=="NumpadDivide") return L"/";
        if(id=="NumpadMultiply") return L"*";
        if(id=="NumpadSubtract") return L"-";
        if(id=="NumpadAdd") return L"+";
        return wide(id.substr(6));
    }
    if (id.rfind("Mouse",0)==0) {
        if(id=="MouseBack") return L"4 / X1";
        if(id=="MouseForward") return L"5 / X2";
        if(id=="MouseWheelUp") return L"↑";
        if(id=="MouseWheelDown") return L"↓";
        if(id=="MouseWheelLeft") return L"←";
        if(id=="MouseWheelRight") return L"→";
        const auto name=wide(id.substr(5));
        return tr(name.c_str());
    }
    if (id=="Backspace") return L"Bksp";
    if (id=="ControlLeft" || id=="ControlRight") return L"Ctrl";
    if (id=="MetaLeft" || id=="MetaRight") return L"Win";
    if (id=="AltLeft" || id=="AltRight") return L"Alt";
    if (id=="ShiftLeft" || id=="ShiftRight") return L"Shift";
    if (id=="ArrowUp") return L"^"; if (id=="ArrowDown") return L"v";
    if (id=="ArrowLeft") return L"<"; if (id=="ArrowRight") return L">";
    if (id=="BracketLeft") return L"["; if (id=="BracketRight") return L"]";
    if (id=="Backquote") return L"`"; if (id=="Semicolon") return L";";
    if (id=="Quote") return L"'"; if (id=="Backslash" || id=="IntlBackslash") return L"\\";
    if (id=="Minus") return L"-"; if (id=="Equal") return L"=";
    if (id=="Comma") return L","; if (id=="Period") return L"."; if (id=="Slash") return L"/";
    if (id=="Escape") return L"Esc"; if (id=="CapsLock") return L"Caps";
    if (id=="ContextMenu") return L"Menu"; if (id=="PrintScreen") return L"Prt\nSc";
    if (id=="ScrollLock") return L"Scr\nLk";
    if (id=="NumLock") return L"Num\nLk";
    if (id=="PageUp") return L"Pg\nUp";
    if (id=="PageDown") return L"Pg\nDn";
    if (id=="Insert") return L"Ins";
    if (id=="Delete") return L"Del";
    if (id=="NonConvert") return L"無変換";
    if (id=="Convert") return L"変換";
    if (id=="KanaMode") return L"かな";
    if (id=="IntlRo") return L"ろ";
    if (id=="IntlYen") return L"¥";
    return wide(id);
}
bool same(const Target& a,const Target& b){return a.group==b.group && a.id==b.id;}
RECT rect_between(POINT a,POINT b) { return {std::min(a.x,b.x),std::min(a.y,b.y),std::max(a.x,b.x)+1,std::max(a.y,b.y)+1}; }
bool crosses(const RECT& rect, POINT from, POINT to) {
    double enter=0, leave=1;
    const auto within=[&](LONG low,LONG high,LONG start,LONG end){
        if(start==end) return start>=low&&start<high;
        const auto delta=static_cast<double>(end-start);
        const double a=(low-start)/delta, b=(high-1-start)/delta;
        enter=std::max(enter,std::min(a,b));
        leave=std::min(leave,std::max(a,b));
        return enter<=leave;
    };
    return within(rect.left,rect.right,from.x,to.x)&&within(rect.top,rect.bottom,from.y,to.y);
}
std::wstring full_label(const std::string& id) {
    if (id=="MouseBack") return std::wstring(tr(L"Back"))+L" (4 / X1)";
    if (id=="MouseForward") return std::wstring(tr(L"Forward"))+L" (5 / X2)";
    if (id.rfind("Mouse",0)==0) {
        const auto name=wide(id.substr(5));
        return tr(name.c_str());
    }
    std::wstring result;
    for (std::size_t i=0;i<id.size();++i) {
        if (i && id[i]>='A' && id[i]<='Z' && id[i-1]>='a' && id[i-1]<='z') result+=L' ';
        result+=static_cast<wchar_t>(id[i]);
    }
    return result;
}
std::filesystem::path choose(HWND owner, const std::filesystem::path& directory, bool create, bool audio) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IFileDialog> dialog;
    if (FAILED(CoCreateInstance(create?CLSID_FileSaveDialog:CLSID_FileOpenDialog, nullptr,
        CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) throw std::runtime_error("Could not open the file picker");

    ComPtr<IShellItem> folder;
    if (FAILED(SHCreateItemFromParsingName(directory.c_str(), nullptr, IID_PPV_ARGS(&folder))) ||
        FAILED(dialog->SetFolder(folder.Get()))) throw std::runtime_error("Could not open the sound pack folder");
    if (!create && !audio) {
        const auto bundled = default_sound_pack_config();
        if (bundled.parent_path().parent_path() != directory && std::filesystem::is_regular_file(bundled)) {
            ComPtr<IShellItem> place;
            if (SUCCEEDED(SHCreateItemFromParsingName(bundled.parent_path().c_str(), nullptr, IID_PPV_ARGS(&place))))
                dialog->AddPlace(place.Get(), FDAP_TOP);
        }
    }

    const auto patterns=audio_file_patterns()+L";*.zip";
    COMDLG_FILTERSPEC filter{tr(audio?L"Audio Files":L"Sound Pack Files"),audio?patterns.c_str():L"soundpack.json;skin.json"};
    dialog->SetFileTypes(1,&filter);
    if(create){dialog->SetFileName(L"soundpack.json");dialog->SetDefaultExtension(L"json");}
    DWORD options=0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_NOCHANGEDIR|
        (create?0:FOS_FILEMUSTEXIST));
    const auto result=dialog->Show(owner);
    if(result==HRESULT_FROM_WIN32(ERROR_CANCELLED)) return {};
    ComPtr<IShellItem> selection;
    PWSTR path=nullptr;
    if(FAILED(result)||FAILED(dialog->GetResult(&selection))||
        FAILED(selection->GetDisplayName(SIGDN_FILESYSPATH,&path))) throw std::runtime_error("Could not read the selected path");
    std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> selected(path,CoTaskMemFree);
    return std::filesystem::path(selected.get());
}

constexpr int random_sound_list=501, assign_all_layers=502, random_sound_prompt=503;
constexpr UINT refresh_dialog_theme=WM_APP+10;
struct RandomSounds {
    std::wstring title;
    std::vector<std::wstring> labels;
    std::vector<std::size_t> checked;
    bool all_layers=false;
    HWND& handle;
    const VisualTheme& theme;
    ControlColors colors;
    HFONT font=nullptr;
    RandomSounds(HWND& dialog, const VisualTheme& appearance) : handle(dialog), theme(appearance) {}
    ~RandomSounds(){if(font)DeleteObject(font);}
};

void layout_random_sounds(HWND window, RandomSounds& state) {
    RECT bounds{};
    GetClientRect(window,&bounds);
    const int dpi=window_dpi(window);
    const auto scale=[dpi](int n){return MulDiv(n,dpi,96);};
    const auto font=editor_font(scale(16),state.theme.font);
    const auto position=[&](int id,int x,int y,int width,int height){
        const auto child=GetDlgItem(window,id);
        MoveWindow(child,x,y,width,height,TRUE);
        SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
    };
    const int margin=scale(12), width=bounds.right-2*margin, height=bounds.bottom;
    position(random_sound_prompt,margin,scale(9),width,scale(40));
    position(random_sound_list,margin,scale(51),width,std::max(scale(32),height-scale(137)));
    position(assign_all_layers,margin,height-scale(79),width,scale(28));
    const int button=std::min(scale(176),(width-scale(8))/2);
    position(IDOK,bounds.right-margin-2*button-scale(8),height-scale(43),button,scale(32));
    position(IDCANCEL,bounds.right-margin-button,height-scale(43),button,scale(32));
    const auto list=GetDlgItem(window,random_sound_list);
    GetClientRect(list,&bounds);
    ListView_SetColumnWidth(list,0,bounds.right);
    if(state.font)DeleteObject(state.font);
    state.font=font;
}

INT_PTR CALLBACK random_sounds_proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    if(message==WM_INITDIALOG){
        auto* state=reinterpret_cast<RandomSounds*>(l);
        state->handle=window;
        SetWindowLongPtrW(window,DWLP_USER,l);
        SetWindowTextW(window,state->title.c_str());
        const auto child=[&](const wchar_t* type,const wchar_t* caption,DWORD style,int id) {
            return CreateWindowExW(0,type,caption,WS_VISIBLE|WS_CHILD|style,0,0,0,0,window,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
        };
        child(L"STATIC",tr(L"Choose sounds to distribute among the selected keys."),SS_LEFT,random_sound_prompt);
        const auto list=child(WC_LISTVIEWW,L"",WS_TABSTOP|WS_BORDER|LVS_REPORT|LVS_NOCOLUMNHEADER,random_sound_list);
        if(!list){EndDialog(window,-1);return TRUE;}
        ListView_SetExtendedListViewStyle(list,LVS_EX_CHECKBOXES|LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
        LVCOLUMNW column{};
        column.mask=LVCF_WIDTH;
        column.cx=1;
        ListView_InsertColumn(list,0,&column);
        for(std::size_t i=0;i<state->labels.size();++i){
            LVITEMW entry{};
            entry.mask=LVIF_TEXT;
            entry.iItem=static_cast<int>(i);
            entry.pszText=const_cast<wchar_t*>(state->labels[i].c_str());
            ListView_InsertItem(list,&entry);
        }
        child(L"BUTTON",tr(L"Assign to All Layers"),BS_AUTOCHECKBOX|WS_TABSTOP,assign_all_layers);
        const auto assign=child(L"BUTTON",tr(L"Assign Sounds"),BS_DEFPUSHBUTTON|WS_TABSTOP,IDOK);
        child(L"BUTTON",tr(L"Cancel"),BS_PUSHBUTTON|WS_TABSTOP,IDCANCEL);
        EnableWindow(assign,FALSE);
        RECT owner{};
        GetWindowRect(GetParent(window),&owner);
        const int dpi=window_dpi(GetParent(window));
        const int width=MulDiv(540,dpi,96), height=MulDiv(460,dpi,96);
        const int x=(owner.left+owner.right-width)/2, y=(owner.top+owner.bottom-height)/2;
        apply_dpi_bounds(window,{x,y,x+width,y+height});
        layout_random_sounds(window,*state);
        state->colors.apply(window,state->theme);
        return TRUE;
    }
    if(message==WM_CLOSE){EndDialog(window,IDCANCEL);return TRUE;}
    auto* state=reinterpret_cast<RandomSounds*>(GetWindowLongPtrW(window,DWLP_USER));
    if(!state) return FALSE;
    if(message==WM_NCDESTROY){
        state->handle=nullptr;
        SetWindowLongPtrW(window,DWLP_USER,0);
        return FALSE;
    }
    if(message==refresh_dialog_theme){
        layout_random_sounds(window,*state);
        state->colors.apply(window,state->theme);
        return TRUE;
    }
    if(message==dpi_changed){
        apply_dpi_bounds(window,*reinterpret_cast<const RECT*>(l));
        layout_random_sounds(window,*state);
        return TRUE;
    }
    if(message==WM_CTLCOLORSTATIC || message==WM_CTLCOLORBTN || message==WM_CTLCOLORDLG){
        if(auto brush=state->colors.color(message,reinterpret_cast<HDC>(w),reinterpret_cast<HWND>(l),state->theme))
            return reinterpret_cast<INT_PTR>(brush);
    }
    if(message==WM_NOTIFY&&w==random_sound_list){
        if(state->theme.custom_controls && reinterpret_cast<NMHDR*>(l)->code==NM_CUSTOMDRAW){
            SetWindowLongPtrW(window,DWLP_MSGRESULT,
                draw_sound_item(*reinterpret_cast<NMLVCUSTOMDRAW*>(l),state->theme));
            return TRUE;
        }
        const auto* change=reinterpret_cast<const NMLISTVIEW*>(l);
        if(change->hdr.code==LVN_ITEMCHANGED&&
            ((change->uOldState^change->uNewState)&LVIS_STATEIMAGEMASK)){
            const auto list=change->hdr.hwndFrom;
            const int count=ListView_GetItemCount(list);
            bool any_checked=false;
            for(int i=0;i<count&&!any_checked;++i) any_checked=ListView_GetCheckState(list,i)!=0;
            EnableWindow(GetDlgItem(window,IDOK),any_checked);
            return TRUE;
        }
    }
    if(message!=WM_COMMAND) return FALSE;
    if(LOWORD(w)==IDCANCEL){EndDialog(window,IDCANCEL);return TRUE;}
    if(LOWORD(w)==IDOK){
        const auto list=GetDlgItem(window,random_sound_list);
        state->checked.clear();
        for(int i=0;i<ListView_GetItemCount(list);++i)
            if(ListView_GetCheckState(list,i)) state->checked.push_back(static_cast<std::size_t>(i));
        if(!state->checked.empty()){
            state->all_layers=IsDlgButtonChecked(window,assign_all_layers)==BST_CHECKED;
            EndDialog(window,IDOK);
        }
        return TRUE;
    }
    return FALSE;
}
}
void MappingEditor::show(const std::filesystem::path& active_manifest) {
    if (hwnd_) { ShowWindow(hwnd_,SW_RESTORE); SetForegroundWindow(hwnd_); return; }
    model_=MappingModel{};
    selected_.clear();
    assets_.clear();
    std::wstring load_error;
    if(!active_manifest.empty()){
        try { model_.open(active_manifest); }
        catch(const std::exception& e){ load_error=localized_error(e.what()); }
    }
    INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_WIN95_CLASSES|ICC_BAR_CLASSES}; InitCommonControlsEx(&cc);
    WNDCLASSW wc{}; wc.lpfnWndProc=proc; wc.hInstance=GetModuleHandleW(nullptr); wc.lpszClassName=L"Keythock.MappingEditor";
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW); wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
    RegisterClassW(&wc);
    hwnd_=CreateWindowExW(WS_EX_APPWINDOW,wc.lpszClassName,tr(L"Keythock — Sound Pack Editor"),WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
        CW_USEDEFAULT,CW_USEDEFAULT,1150,695,nullptr,nullptr,wc.hInstance,this);
    if(hwnd_) {
        set_initial_size(hwnd_,1150,695);
        ShowWindow(hwnd_,SW_SHOWNORMAL);
        SetForegroundWindow(hwnd_);
        UpdateWindow(hwnd_);
        if(!load_error.empty()) MessageBoxW(hwnd_,load_error.c_str(),L"Keythock",MB_ICONERROR);
    }
}
LRESULT CALLBACK MappingEditor::proc(HWND window,UINT msg,WPARAM w,LPARAM l) {
    auto* self=reinterpret_cast<MappingEditor*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(msg==WM_NCCREATE) { self=static_cast<MappingEditor*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams); self->hwnd_=window; SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self)); }
    if(!self) return DefWindowProcW(window,msg,w,l);
    try { return self->handle(msg,w,l); }
    catch(const std::exception& ex){ auto error=localized_error(ex.what()); MessageBoxW(window,error.c_str(),L"Keythock",MB_ICONERROR); return 0; }
}
void MappingEditor::controls() {
    controls_.clear();
    BufferedPaintInit();
    field_index_=0;
    ACCEL accelerators[]{
        {FVIRTKEY|FCONTROL,'Z',undo},
        {FVIRTKEY|FCONTROL,'Y',redo},
        {FVIRTKEY|FCONTROL|FSHIFT,'Z',redo},
        {FVIRTKEY|FCONTROL,'S',save_skin},
    };
    shortcuts_=CreateAcceleratorTableW(accelerators,ARRAYSIZE(accelerators));
    auto child=[&](const wchar_t* cls,const wchar_t* text,DWORD style,int x,int y,int width,int height,int id){
        auto h=CreateWindowExW(0,cls,tr(text),WS_CHILD|WS_VISIBLE|style,x,y,width,height,hwnd_,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
        controls_.push_back({h,{x,y,x+width,y+height},text}); return h;
    };
    auto button=[&](const wchar_t* text,int x,int y,int width,int id){ return child(L"BUTTON",text,BS_PUSHBUTTON,x,y,width,28,id); };
    button(L"New Sound Pack",12,12,150,new_skin); button(L"Open Sound Pack",168,12,150,open_skin); button(L"Import Audio",324,12,135,import_audio);
    button(L"Refresh",465,12,95,rescan); button(L"Save and Apply",566,12,165,save_skin); button(L"Undo",737,12,90,undo); button(L"Redo",833,12,75,redo);
    random_button_=button(L"Randomize Selected",914,12,206,randomize);
    layout_=child(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL,12,48,110,100,layout_id);
    for(auto s:{L"ANSI",L"ISO",L"JIS"}) SendMessageW(layout_,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s)); SendMessageW(layout_,CB_SETCURSEL,0,0);
    child(L"BUTTON",L"Press",BS_AUTORADIOBUTTON|WS_GROUP|WS_TABSTOP,130,48,105,28,press_id);
    child(L"BUTTON",L"Release",BS_AUTORADIOBUTTON,240,48,123,28,release_id);
    child(L"BUTTON",L"Repeat Sound",BS_AUTORADIOBUTTON,368,48,170,28,repeat_id);
    CheckRadioButton(hwnd_,press_id,repeat_id,press_id);
    child(L"BUTTON",L"Apply to Selection",BS_PUSHBUTTON|WS_GROUP,545,48,175,28,apply_sound);
    restore_button_=button(L"Reset Selected Keys",726,48,190,restore_default);
    restore_all_button_=button(L"Reset Entire Sound Pack",922,48,198,restore_all);
    button(L"Repeat On",12,489,150,repeat_on); button(L"Repeat Off",168,489,150,repeat_off);
    child(L"STATIC",L"Sound Library",SS_LEFT,825,94,290,22,0);
    child(L"STATIC",L"Drop audio files here",SS_LEFT,825,116,290,24,0);
    list_=child(WC_TREEVIEWW,L"",WS_BORDER|WS_TABSTOP|TVS_HASBUTTONS|TVS_HASLINES|TVS_LINESATROOT|TVS_SHOWSELALWAYS|TVS_INFOTIP,825,142,295,320,list_id);
    SetWindowSubclass(list_,library_proc,1,reinterpret_cast<DWORD_PTR>(this));
    DragAcceptFiles(list_,TRUE);
    preview_button_=button(L"Preview",825,472,122,preview_sound);
    const auto mute=child(L"BUTTON",L"Mute Preview",BS_AUTOCHECKBOX|WS_TABSTOP,954,472,166,27,preview_mute);
    SendMessageW(mute,BM_SETCHECK,preview_muted_?BST_CHECKED:BST_UNCHECKED,0);
    preview_slider_=child(TRACKBAR_CLASSW,L"",TBS_NOTICKS|WS_TABSTOP,825,503,235,29,preview_volume);
    SendMessageW(preview_slider_,TBM_SETRANGE,FALSE,MAKELPARAM(0,100));
    SendMessageW(preview_slider_,TBM_SETPOS,TRUE,preview_volume_);
    preview_value_=child(L"STATIC",L"",SS_LEFT,1064,504,56,25,0);
    button(L"Keyboard Default",324,489,230,keyboard_default);
    button(L"Mouse Default",560,489,225,mouse_default);
    child(L"STATIC",L"Drag to paint. Right-drag to erase. Shift fills a box. Ctrl selects.",SS_LEFT,12,522,805,22,0);
    child(L"STATIC",L"Preview Volume",SS_LEFT,825,534,295,24,0);
    status_=child(L"STATIC",L"",SS_LEFT|SS_ENDELLIPSIS,12,544,805,21,0);
    test_text_=child(L"EDIT",L"",WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL,26,596,550,25,test_text);
    SendMessageW(test_text_,EM_SETCUEBANNER,FALSE,reinterpret_cast<LPARAM>(tr(L"Type here to test keyboard sounds")));
    test_click_=child(L"BUTTON",L"Test Click",BS_PUSHBUTTON|WS_TABSTOP,592,593,180,30,test_click);
    child(L"STATIC",L"Test Scroll",SS_LEFT,790,597,120,24,0);
    test_scroll_=child(TRACKBAR_CLASSW,L"",WS_TABSTOP|TBS_NOTICKS,915,592,187,31,test_scroll);
    SendMessageW(test_scroll_,TBM_SETRANGE,FALSE,MAKELPARAM(0,100));
    SendMessageW(test_scroll_,TBM_SETPOS,TRUE,50);
    SetWindowSubclass(test_scroll_,test_scroll_proc,1,0);
    // The group box must be behind its sibling test controls when it repaints.
    child(L"BUTTON",L"Input Sound Test",BS_GROUPBOX|WS_CLIPSIBLINGS,12,569,1108,67,0);
    tooltip_=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP,
        CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,hwnd_,nullptr,GetModuleHandleW(nullptr),nullptr);
    DragAcceptFiles(hwnd_,TRUE); update_preview_settings(); resize(); refresh();
}
void MappingEditor::refresh_language() {
    if(!hwnd_)return;
    SetWindowTextW(hwnd_,tr(L"Keythock — Sound Pack Editor"));
    for(const auto& control:controls_)
        if(*control.caption)SetWindowTextW(control.h,tr(control.caption));
    SendMessageW(test_text_,EM_SETCUEBANNER,FALSE,reinterpret_cast<LPARAM>(tr(L"Type here to test keyboard sounds")));
    refresh();
    rebuild_layout();
    refresh_status();
}
void MappingEditor::refresh_theme() {
    if(!hwnd_)return;
    for(const auto& font:key_fonts_) if(font.second)DeleteObject(font.second);
    key_fonts_.clear();
    resize();
    colors_.apply(hwnd_,theme_,tooltip_);
    if(random_dialog_)SendMessageW(random_dialog_,refresh_dialog_theme,0,0);
}
void MappingEditor::resize(){
    if(controls_.empty())return;RECT r{};GetClientRect(hwnd_,&r);sx_=r.right/1130.0;sy_=r.bottom/645.0;
    const int pixels=std::max(14,static_cast<int>(17*std::min(sx_,sy_)));
    auto next=editor_font(pixels, theme_.font);
    for(auto& c:controls_){MoveWindow(c.h,static_cast<int>(c.rect.left*sx_),static_cast<int>(c.rect.top*sy_),static_cast<int>((c.rect.right-c.rect.left)*sx_),static_cast<int>((c.rect.bottom-c.rect.top)*sy_),TRUE);SendMessageW(c.h,WM_SETFONT,reinterpret_cast<WPARAM>(next),TRUE);}
    SendMessageW(tooltip_,WM_SETFONT,reinterpret_cast<WPARAM>(next),FALSE);
    if(font_)DeleteObject(font_);
    font_=next;
    rebuild_layout();
}
void MappingEditor::rebuild_layout() {
    for(std::size_t i=0;i<tiles_.size();++i){
        TOOLINFOW tool{sizeof(tool)}; tool.hwnd=hwnd_; tool.uId=i+1;
        SendMessageW(tooltip_,TTM_DELTOOLW,0,reinterpret_cast<LPARAM>(&tool));
    }
    tiles_.clear();
    const auto layout=SendMessageW(layout_,CB_GETCURSEL,0,0); const bool iso=layout==1,jis=layout==2;
    constexpr int unit=33, h=33;
    auto row=[&](int x,int y,std::initializer_list<std::pair<unsigned,double>> codes){
        for(const auto& code:codes) { auto id=physical_id(Group::keyboard,code.first); auto width=static_cast<int>(code.second*unit); tiles_.push_back({{x,y,x+width-2,y+h}, {Group::keyboard,id}, label(id), full_label(id)}); x+=width; }
    };
    row(12,96,{{1,1},{59,1},{60,1},{61,1},{62,1},{63,1},{64,1},{65,1},{66,1},{67,1},{68,1},{87,1},{88,1}});
    row(12,137,{{41,1},{2,1},{3,1},{4,1},{5,1},{6,1},{7,1},{8,1},{9,1},{10,1},{11,1},{12,1},{13,1}});
    if(jis) row(441,137,{{0x7d,1},{14,1}}); else row(441,137,{{14,2}});
    row(12,176,{{15,1.5},{16,1},{17,1},{18,1},{19,1},{20,1},{21,1},{22,1},{23,1},{24,1},{25,1},{26,1},{27,1},{43,1.5}});
    row(12,215,{{58,1.75},{30,1},{31,1},{32,1},{33,1},{34,1},{35,1},{36,1},{37,1},{38,1},{39,1},{40,1},{28,2.25}});
    if(iso) row(12,254,{{42,1.25},{86,1},{44,1},{45,1},{46,1},{47,1},{48,1},{49,1},{50,1},{51,1},{52,1},{53,1},{54,2.75}});
    else if(jis) row(12,254,{{42,2.25},{44,1},{45,1},{46,1},{47,1},{48,1},{49,1},{50,1},{51,1},{52,1},{53,1},{0x73,1},{54,1.75}});
    else row(12,254,{{42,2.25},{44,1},{45,1},{46,1},{47,1},{48,1},{49,1},{50,1},{51,1},{52,1},{53,1},{54,2.75}});
    if(jis) row(12,293,{{29,1.25},{0x15b,1},{56,1},{0x7b,1.2},{57,3.1},{0x79,1.2},{0x70,1.2},{0x138,1},{0x15c,1},{0x15d,1},{0x11d,1.25}});
    else row(12,293,{{29,1.25},{0x15b,1.25},{56,1.25},{57,6.25},{0x138,1.25},{0x15c,1.25},{0x15d,1.25},{0x11d,1.25}});
    row(526,96,{{0x137,1},{70,1},{0x245,1}}); row(526,137,{{0x152,1},{0x147,1},{0x149,1}}); row(526,176,{{0x153,1},{0x14f,1},{0x151,1}});
    row(559,254,{{0x148,1}}); row(526,293,{{0x14b,1},{0x150,1},{0x14d,1}});
    row(645,137,{{69,1},{0x135,1},{55,1},{74,1}}); row(645,176,{{71,1},{72,1},{73,1},{78,1}});
    row(645,215,{{75,1},{76,1},{77,1}}); row(645,254,{{79,1},{80,1},{81,1},{0x11c,1}}); row(645,293,{{82,2},{83,1}});
    for(unsigned i=1;i<=9;++i){ auto id=physical_id(Group::mouse,i); int x=12+static_cast<int>(i-1)*88; tiles_.push_back({{x,371,x+82,407},{Group::mouse,id},label(id),full_label(id)}); }
    for(unsigned key=13;key<=24;++key){
        auto id=function_id(key);
        const int x=12+static_cast<int>(key-13)*50;
        tiles_.push_back({{x,439,x+46,473},{Group::keyboard,id},wide(id),wide(id)});
    }
    for(std::size_t i=0;i<tiles_.size();++i){
        auto& t=tiles_[i];
        t.rect={static_cast<LONG>(t.rect.left*sx_),static_cast<LONG>(t.rect.top*sy_),static_cast<LONG>(t.rect.right*sx_),static_cast<LONG>(t.rect.bottom*sy_)};
        TOOLINFOW tool{sizeof(tool)};
        tool.hwnd=hwnd_; tool.uId=i+1; tool.uFlags=TTF_SUBCLASS;
        tool.rect=t.rect; tool.lpszText=t.full_name.data();
        SendMessageW(tooltip_,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&tool));
    }
    fit_key_labels();
    InvalidateRect(hwnd_,nullptr,FALSE);
}
void MappingEditor::fit_key_labels() {
    const auto dc=GetDC(hwnd_);
    if(!dc) return;
    const auto original_font=GetCurrentObject(dc,OBJ_FONT);
    const int preferred_pixels=std::max(10,static_cast<int>(14*std::min(sx_,sy_)));

    for(auto& tile:tiles_){
        RECT interior=tile.rect;
        InflateRect(&interior,-2,-2);
        for(int pixels=preferred_pixels;pixels>=6;--pixels){
            auto [font, added]=key_fonts_.try_emplace(pixels,nullptr);
            if(added) font->second=editor_font(pixels, theme_.font);
            if(!font->second) continue;
            SelectObject(dc,font->second);

            RECT measured{};
            if(!DrawTextW(dc,tile.label.c_str(),-1,&measured,key_text_flags|DT_CALCRECT)) continue;
            const auto width=interior.right-interior.left;
            const auto height=interior.bottom-interior.top;
            if(measured.right>width || measured.bottom>height) continue;

            tile.text_font=font->second;
            tile.text_rect=interior;
            tile.text_rect.top+=(height-measured.bottom)/2;
            break;
        }
    }
    SelectObject(dc,original_font);
    ReleaseDC(hwnd_,dc);
}
void MappingEditor::refresh() {
    const auto previous=brush_sound();
    assets_=model_.files();
    library_items_.clear();
    SendMessageW(list_,WM_SETREDRAW,FALSE,0);
    TreeView_DeleteAllItems(list_);
    if(model_.ready()) {
        auto insert=[&](HTREEITEM parent, std::wstring label, LPARAM data) {
            TVINSERTSTRUCTW entry{};
            entry.hParent=parent;
            entry.hInsertAfter=TVI_LAST;
            entry.item.mask=TVIF_TEXT|TVIF_PARAM;
            entry.item.pszText=label.data();
            entry.item.lParam=data;
            return reinterpret_cast<HTREEITEM>(SendMessageW(list_,TVM_INSERTITEMW,0,reinterpret_cast<LPARAM>(&entry)));
        };
        const auto manifest=model_.manifest();
        auto root=insert(TVI_ROOT,manifest==default_sound_pack_config()?tr(L"Default"):manifest.parent_path().filename().wstring(),0);
        std::map<std::string,HTREEITEM> folders;
        folders.emplace("keyboard",insert(root,tr(L"Keyboard"),-1));
        folders.emplace("mouse",insert(root,tr(L"Mouse"),-2));
        for(std::size_t i=0;i<assets_.size();++i) {
            const auto path=std::filesystem::u8path(assets_[i]);
            auto parent=root;
            std::filesystem::path relative;
            for(const auto& component:path.parent_path()) {
                relative/=component;
                auto [it,created]=folders.try_emplace(relative.generic_u8string(),nullptr);
                if(created) it->second=insert(parent,component.wstring(),0);
                parent=it->second;
            }
            library_items_.push_back(insert(parent,path.filename().wstring(),static_cast<LPARAM>(i+1)));
        }
        TreeView_Expand(list_,root,TVE_EXPAND);
        const auto selected=std::find(assets_.begin(),assets_.end(),previous);
        TreeView_SelectItem(list_,selected==assets_.end()?root:library_items_[selected-assets_.begin()]);
    }
    SendMessageW(list_,WM_SETREDRAW,TRUE,0);
    InvalidateRect(list_,nullptr,TRUE);
    refresh_status();
}
void MappingEditor::refresh_status() {
    EnableWindow(restore_button_,std::any_of(selected_.begin(),selected_.end(),
        [&](const Target& target){return model_.overridden(target);}));
    EnableWindow(restore_all_button_,model_.can_restore_all());
    EnableWindow(random_button_,model_.ready()&&!selected_.empty()&&!assets_.empty());
    EnableWindow(preview_button_,!preview_muted_&&preview_volume_>0&&!brush_sound().empty());
    std::wstring status=model_.ready()?model_.manifest().parent_path().filename().wstring():tr(L"Create or open a sound pack to get started.");
    if(model_.dirty()) status+=std::wstring(L"  [")+tr(L"Unsaved")+L"]";
    status+=std::wstring(L"  |  ")+tr(L"Selected")+L": "+std::to_wstring(selected_.size());
    if(!selected_.empty()){
        const auto value=model_.ready()?model_.value(selected_.front(),field()):std::string{};
        status+=L"  |  "+full_label(selected_.front().id);
        if(model_.ready()) status+=L": "+(value.empty()?tr(L"Built-in / unset"):wide(value));
    }
    SetWindowTextW(status_,status.c_str()); InvalidateRect(hwnd_,nullptr,FALSE);
}
void MappingEditor::paint() {
    PAINTSTRUCT ps{};
    const auto target=BeginPaint(hwnd_,&ps);
    HDC buffer=nullptr;
    const auto paint=BeginBufferedPaint(target,&ps.rcPaint,BPBF_COMPATIBLEBITMAP,nullptr,&buffer);
    const auto dc=paint?buffer:target;
    FillRect(dc,&ps.rcPaint,colors_.background()?colors_.background():GetSysColorBrush(COLOR_WINDOW));
    RECT bounds{};GetClientRect(hwnd_,&bounds);draw_visual_background(dc,bounds,theme_);
    const auto previous_font=SelectObject(dc,font_?font_:GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,theme_.foreground); const auto* caption=tr(L"Mouse Buttons and Scroll Wheel"); TextOutW(dc,static_cast<int>(12*sx_),static_cast<int>(350*sy_),caption,lstrlenW(caption));
    const auto* extra=tr(L"Extra Keys (F13-F24)");
    TextOutW(dc,static_cast<int>(12*sx_),static_cast<int>(415*sy_),extra,lstrlenW(extra));
    const int left[]{130,240,368}, right[]{235,363,538};
    for(int layer=0;layer<3;++layer){
        RECT swatch{static_cast<LONG>(left[layer]*sx_),static_cast<LONG>(79*sy_),
            static_cast<LONG>(right[layer]*sx_),static_cast<LONG>((layer==field_index_?85:82)*sy_)};
        const auto tint=CreateSolidBrush(layer==field_index_?theme_.brushes[layer]:theme_.layers[layer]);
        FillRect(dc,&swatch,tint);
        DeleteObject(tint);
    }
    const auto layer=field();
    const auto selected_sound=brush_sound();
    for(const auto& tile:tiles_){
        RECT overlap{};
        if(!IntersectRect(&overlap,&tile.rect,&ps.rcPaint)) continue;
        const auto selected=std::any_of(selected_.begin(),selected_.end(),[&](const Target& t){return same(t,tile.target);});
        const auto under_brush=std::any_of(stroke_.begin(),stroke_.end(),[&](const Target& t){return same(t,tile.target);});
        const auto mapped=model_.has_layer(tile.target,layer);
        auto color=theme_.key;
        if((mapped&&!under_brush)||gesture_==Gesture::brush){
            if(under_brush|| (mapped&&!selected_sound.empty()&&model_.value(tile.target,layer)==selected_sound))
                color=theme_.brushes[field_index_];
            else if(mapped) color=theme_.layers[field_index_];
        }
        HBRUSH brush=CreateSolidBrush(color); FillRect(dc,&tile.rect,brush); DeleteObject(brush); FrameRect(dc,&tile.rect,reinterpret_cast<HBRUSH>(GetStockObject(GRAY_BRUSH)));
        if(tile.text_font){
            SelectObject(dc,tile.text_font);
            RECT text_rect=tile.text_rect;
            DrawTextW(dc,tile.label.c_str(),-1,&text_rect,key_text_flags);
        }
        if(selected) FrameRect(dc,&tile.rect,reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    }
    if(gesture_==Gesture::select||gesture_==Gesture::box) {auto r=rect_between(begin_,end_); DrawFocusRect(dc,&r);}
    SelectObject(dc,previous_font);
    if(paint) EndBufferedPaint(paint,TRUE);
    EndPaint(hwnd_,&ps);
}
void MappingEditor::select_region() {
    auto r=rect_between(begin_,end_); if(!append_) selected_.clear();
    for(const auto& tile:tiles_) { RECT intersect{}; if(!IntersectRect(&intersect,&r,&tile.rect)) continue;
        auto found=std::find_if(selected_.begin(),selected_.end(),[&](const Target&t){return same(t,tile.target);});
        if(found==selected_.end()) selected_.push_back(tile.target); else if(append_&&r.right-r.left<=4&&r.bottom-r.top<=4) selected_.erase(found);
    }
}
std::string MappingEditor::brush_sound() const {
    TVITEMW item{};
    item.mask=TVIF_PARAM;
    item.hItem=TreeView_GetSelection(list_);
    if(!item.hItem||!SendMessageW(list_,TVM_GETITEMW,0,reinterpret_cast<LPARAM>(&item))||
        item.lParam<=0||static_cast<std::size_t>(item.lParam)>assets_.size()) return {};
    return assets_[static_cast<std::size_t>(item.lParam-1)];
}
Group MappingEditor::library_group() const {
    for(auto node=TreeView_GetSelection(list_);node;node=TreeView_GetParent(list_,node)) {
        TVITEMW item{};
        item.mask=TVIF_PARAM;
        item.hItem=node;
        if(SendMessageW(list_,TVM_GETITEMW,0,reinterpret_cast<LPARAM>(&item))&&item.lParam==-2)
            return Group::mouse;
    }
    return Group::keyboard;
}
bool MappingEditor::translate(MSG& message) const {
    if (test_text_&&message.hwnd==test_text_) return false;
    return hwnd_&&shortcuts_&&gesture_==Gesture::none&&GetAncestor(message.hwnd,GA_ROOT)==hwnd_&&
        TranslateAcceleratorW(hwnd_,shortcuts_,&message);
}
InputSoundScope MappingEditor::input_scope() const {
    if(!hwnd_) return {};
    return {hwnd_,test_text_,test_click_,test_scroll_};
}
void MappingEditor::begin_gesture(POINT at, WPARAM keys, bool erase) {
    if(gesture_!=Gesture::none||at.y<90*sy_||at.y>474*sy_||at.x>=820*sx_) return;
    brush_sound_=brush_sound();
    if(erase){
        if(!model_.ready()) return;
        gesture_=Gesture::erase;
    }else if(!model_.ready()||brush_sound_.empty()||(keys&MK_CONTROL)){
        gesture_=Gesture::select;
        append_=(keys&MK_CONTROL)!=0;
    }else{
        gesture_=(keys&MK_SHIFT)?Gesture::box:Gesture::brush;
        append_=false;
    }
    begin_=end_=at;
    stroke_.clear();
    if(gesture_!=Gesture::select) selected_.clear();
    SetFocus(hwnd_);
    SetCapture(hwnd_);
    move_gesture(at);
    InvalidateRect(hwnd_,nullptr,FALSE);
}
void MappingEditor::move_gesture(POINT next) {
    if(gesture_==Gesture::brush||gesture_==Gesture::erase){
        for(const auto& tile:tiles_){
            if(!crosses(tile.rect,end_,next)||std::any_of(stroke_.begin(),stroke_.end(),
                [&](const Target& t){return same(t,tile.target);})) continue;
            stroke_.push_back(tile.target);
            InvalidateRect(hwnd_,&tile.rect,FALSE);
        }
    }else{
        const auto old=rect_between(begin_,end_), current=rect_between(begin_,next);
        RECT dirty{};
        UnionRect(&dirty,&old,&current);
        InvalidateRect(hwnd_,&dirty,FALSE);
    }
    end_=next;
}
void MappingEditor::finish_gesture() {
    const auto finished=gesture_;
    gesture_=Gesture::none;
    ReleaseCapture();
    if(finished==Gesture::select||finished==Gesture::box){
        select_region();
        if(finished==Gesture::box) model_.apply(selected_,field(),brush_sound_);
    }else{
        selected_=std::move(stroke_);
        stroke_.clear();
        if(finished==Gesture::erase) model_.erase_layer(selected_,field());
        else model_.apply(selected_,field(),brush_sound_);
    }
    refresh_status();
}
std::string MappingEditor::selected_file() const {
    auto sound=brush_sound();
    if(sound.empty()) throw std::runtime_error("Select an audio file first");
    return sound;
}
std::string MappingEditor::field() const { return field_index_==1?"release":field_index_==2?"repeat_sound":"press"; }
void MappingEditor::save(){ if(!model_.ready()) return; auto bank=model_.save(); activate_(std::move(bank),model_.manifest()); refresh(); }
bool MappingEditor::can_discard(){ if(!model_.dirty()) return true; auto answer=MessageBoxW(hwnd_,tr(L"Save changes to the current sound pack?"),L"Keythock",MB_YESNOCANCEL|MB_ICONQUESTION); if(answer==IDCANCEL) return false; if(answer==IDYES) save(); return true; }
bool MappingEditor::close(){
    if(!hwnd_) return true;
    try { if(!can_discard()) return false; DestroyWindow(hwnd_); model_=MappingModel{}; return true; }
    catch(const std::exception& e) { auto error=localized_error(e.what()); MessageBoxW(hwnd_,error.c_str(),L"Keythock",MB_ICONERROR); return false; }
}
void MappingEditor::import(const std::vector<std::filesystem::path>& paths, std::optional<Target> dropped_key){
    if(paths.empty()) return;
    const bool has_audio=std::any_of(paths.begin(),paths.end(),[](const auto& path){return !is_mechvibes_zip(path);});
    if(!model_.ready()&&std::none_of(paths.begin(),paths.end(),is_mechvibes_zip))
        throw std::runtime_error("Create or open a sound pack before importing a sound");
    if(has_audio&&MessageBoxW(hwnd_,tr(paths.size()==1?L"Copy this audio file into the current sound pack?":L"Copy these audio files into the current sound pack?"),
        L"Keythock",MB_YESNO|MB_ICONQUESTION)!=IDYES) return;

    std::string relative;
    std::string direct_sound;
    const auto group=dropped_key?dropped_key->group:library_group();
    std::exception_ptr first_error;
    for(const auto& path:paths){
        try {
            if(!is_mechvibes_zip(path)){
                relative=model_.import_file(path,group);
                direct_sound=relative;
            }else if(model_.ready()){
                relative=model_.import_pack(path,group);
            }else{
                const auto root=soundpacks_path();
                std::filesystem::create_directories(root);
                const auto directory=make_pack_folder(root,path);
                try {
                    MappingModel draft;
                    draft.create(directory/L"soundpack.json");
                    relative=draft.import_pack(path);
                    model_=std::move(draft);
                } catch (...) {
                    // The folder was just created for this draft; remove it with any extracted clips.
                    std::error_code ec;
                    std::filesystem::remove_all(directory,ec);
                    throw;
                }
            }
        }
        catch(const std::exception&){ if(!first_error) first_error=std::current_exception(); }
    }
    if(dropped_key&&!direct_sound.empty()){
        if(std::none_of(selected_.begin(),selected_.end(),[&](const Target& target){return same(target,*dropped_key);}))
            selected_={*dropped_key};
        model_.apply(selected_,field(),direct_sound);
    }
    refresh();
    const auto found=std::find(assets_.begin(),assets_.end(),relative);
    if(found!=assets_.end()) {
        const auto item=library_items_[found-assets_.begin()];
        TreeView_SelectItem(list_,item);
        TreeView_EnsureVisible(list_,item);
    }
    refresh_status();
    if(first_error) std::rethrow_exception(first_error);
}
void MappingEditor::update_preview_settings() {
    SetWindowTextW(preview_value_,(std::to_wstring(preview_volume_)+L"%").c_str());
    preview_settings_(preview_volume_,preview_muted_);
    refresh_status();
}
void MappingEditor::randomize_selected() {
    if(!model_.ready()||selected_.empty()||assets_.empty()) return;
    const wchar_t* layers[]{tr(L"Press"),tr(L"Release"),tr(L"Repeat Sound")};
    RandomSounds state(random_dialog_,theme_);
    state.title=std::wstring(tr(L"Randomize Selected"))+L" — "+layers[field_index_];
    for(const auto& asset:assets_) state.labels.push_back(wide(asset));
    state.checked.reserve(state.labels.size());

    struct alignas(DWORD) {
        DLGTEMPLATE dialog;
        WORD menu, window_class, title;
    } layout{};
    layout.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_CLIPCHILDREN|DS_MODALFRAME|DS_CENTER;
    layout.dialog.cx=320;
    layout.dialog.cy=245;
    const auto result=DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&layout.dialog,hwnd_,
        random_sounds_proc,reinterpret_cast<LPARAM>(&state));
    if(result==-1) throw std::runtime_error("Could not open the sound selection dialog");
    if(result!=IDOK) return;
    std::vector<std::string> sounds;
    sounds.reserve(state.checked.size());
    for(const auto index:state.checked) sounds.push_back(assets_[index]);
    model_.randomize(selected_,field(),std::move(sounds),state.all_layers);
}
void MappingEditor::preview(){
    const auto sound=brush_sound();
    if(!model_.ready()||preview_muted_||!preview_volume_||sound.empty()) return;
    auto pcm=decode_audio(model_.manifest().parent_path()/std::filesystem::u8path(sound),pcm_budget);
    if(pcm->size()/2>10u*sample_rate) throw std::runtime_error("Clip exceeds ten seconds");
    preview_(std::move(pcm));
}
void MappingEditor::command(int id){
    if(id==new_skin||id==open_skin){ if(!can_discard())return; auto root=soundpacks_path(); std::filesystem::create_directories(root); auto p=choose(hwnd_,root,id==new_skin,false); if(p.empty())return; if(id==new_skin)model_.create(p);else model_.open(p);selected_.clear(); }
    else if(id==import_audio){
        const auto root=model_.ready()?model_.manifest().parent_path():soundpacks_path();
        std::filesystem::create_directories(root);
        // Start in the folder that will receive the imported sounds.
        auto source_dir=root/(library_group()==Group::mouse?L"mouse":L"keyboard");
        if(!std::filesystem::is_directory(source_dir)) source_dir=root/L"audio";
        auto p=choose(hwnd_,std::filesystem::is_directory(source_dir)?source_dir:root,false,true); if(!p.empty())import({p}); return; }
    else if(id==save_skin) {save();return;}
    else if(id==undo)model_.undo(); else if(id==redo)model_.redo(); else if(id==preview_sound){preview();return;}
    else if(id==apply_sound)model_.apply(selected_,field(),selected_file());
    else if(id==restore_default)model_.restore(selected_);
    else if(id==restore_all)model_.restore_all();
    else if(id==randomize){
        // Assignments do not change the library. Keep its expanded folders and scroll position.
        randomize_selected();
        refresh_status();
        return;
    }
    else if(id==keyboard_default||id==mouse_default)model_.apply({{id==keyboard_default?Group::keyboard:Group::mouse,""}},field(),selected_file());
    else if(id==repeat_on||id==repeat_off)model_.repeat(selected_,id==repeat_on);
    else if(id==layout_id){selected_.clear();rebuild_layout();}
    refresh();
}
LRESULT CALLBACK MappingEditor::library_proc(HWND window, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data) {
    if(msg==WM_NCDESTROY) RemoveWindowSubclass(window,library_proc,id);
    if(msg!=WM_DROPFILES) return DefSubclassProc(window,msg,w,l);
    auto* self=reinterpret_cast<MappingEditor*>(data);
    try { self->drop_files(reinterpret_cast<HDROP>(w),true); }
    catch(const std::exception& ex){const auto error=localized_error(ex.what());MessageBoxW(self->hwnd_,error.c_str(),L"Keythock",MB_ICONERROR);}
    return 0;
}
void MappingEditor::drop_files(HDROP drop, bool library) {
    POINT point{};
    const bool in_client=DragQueryPoint(drop,&point)!=FALSE;
    if(library&&in_client) {
        TVHITTESTINFO hit{};
        hit.pt=point;
        if(auto node=TreeView_HitTest(list_,&hit)) TreeView_SelectItem(list_,node);
    }
    std::vector<std::filesystem::path> paths;
    const auto count=DragQueryFileW(drop,0xffffffff, nullptr,0);
    struct DropHandle { HDROP handle; ~DropHandle(){DragFinish(handle);} } guard{drop};
    const auto target=std::find_if(tiles_.begin(),tiles_.end(),[&](const Tile& tile){return PtInRect(&tile.rect,point);});
    const bool apply=!library&&target!=tiles_.end();
    // A key has one sound per field. Multiple files can instead go into the library.
    for(UINT i=0;i<(apply?std::min(count,1u):count);++i){
        const auto length=DragQueryFileW(drop,i,nullptr,0);
        std::wstring path(length+1,L'\0');
        if(DragQueryFileW(drop,i,path.data(),length+1)){path.resize(length);paths.emplace_back(path);}
    }
    import(paths,apply?std::optional<Target>(target->target):std::nullopt);
}
LRESULT CALLBACK MappingEditor::test_scroll_proc(HWND window, UINT message, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR) {
    if(message==WM_NCDESTROY) RemoveWindowSubclass(window,test_scroll_proc,id);
    if(message==WM_MOUSEWHEEL||message==WM_MOUSEHWHEEL){
        const int position=static_cast<int>(SendMessageW(window,TBM_GETPOS,0,0));
        const int step=GET_WHEEL_DELTA_WPARAM(w)>0?5:-5;
        SendMessageW(window,TBM_SETPOS,TRUE,std::clamp(position+step,0,100));
        return 0;
    }
    return DefSubclassProc(window,message,w,l);
}
LRESULT MappingEditor::handle(UINT msg,WPARAM w,LPARAM l){
    switch(msg){
    case WM_CREATE:controls();refresh_theme();return 0;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        if (auto brush = colors_.color(msg, reinterpret_cast<HDC>(w), reinterpret_cast<HWND>(l), theme_))
            return reinterpret_cast<LRESULT>(brush);
        break;
    case WM_SIZE:if(w!=SIZE_MINIMIZED)resize();return 0;
    case dpi_changed:
        apply_dpi_bounds(hwnd_, *reinterpret_cast<const RECT*>(l));
        return 0;
    case WM_GETMINMAXINFO:
        set_minimum_size(hwnd_, *reinterpret_cast<MINMAXINFO*>(l), 940, 535);
        return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:paint();return 0;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        if(test_scroll_&&WindowFromPoint({GET_X_LPARAM(l),GET_Y_LPARAM(l)})==test_scroll_)
            return SendMessageW(test_scroll_,msg,w,l);
        break;
    case WM_HSCROLL:
        if(reinterpret_cast<HWND>(l)==preview_slider_){
            preview_volume_=static_cast<int>(SendMessageW(preview_slider_,TBM_GETPOS,0,0));
            update_preview_settings();
        }
        return 0;
    case WM_NOTIFY:{
        const auto& notice=*reinterpret_cast<const NMHDR*>(l);
        if(notice.hwndFrom==list_) {
            if(notice.code==NM_CUSTOMDRAW && theme_.custom_controls){
                auto& draw=*reinterpret_cast<NMTVCUSTOMDRAW*>(l);
                if(draw.nmcd.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;
                if(draw.nmcd.dwDrawStage==CDDS_ITEMPREPAINT){
                    const bool selected=(draw.nmcd.uItemState&CDIS_SELECTED)!=0;
                    draw.clrText=selected?theme_.selection_foreground:theme_.control_foreground;
                    draw.clrTextBk=selected?theme_.selection:theme_.control_background;
                    return CDRF_NEWFONT;
                }
            }
            if(notice.code==TVN_SELCHANGEDW) refresh_status();
            if(notice.code==NM_DBLCLK&&!brush_sound().empty()) preview();
            if(notice.code==TVN_GETINFOTIPW) {
                // Show the full path when a narrow library clips a long file name.
                auto& tip=*reinterpret_cast<NMTVGETINFOTIPW*>(l);
                TVITEMW item{}; item.mask=TVIF_PARAM; item.hItem=tip.hItem;
                std::wstring text;
                if(tip.hItem&&SendMessageW(list_,TVM_GETITEMW,0,reinterpret_cast<LPARAM>(&item))&&
                    item.lParam>0&&static_cast<std::size_t>(item.lParam)<=assets_.size())
                    text=wide(assets_[static_cast<std::size_t>(item.lParam-1)]);
                else {
                    wchar_t label[512]{};
                    item.mask=TVIF_TEXT; item.pszText=label; item.cchTextMax=ARRAYSIZE(label);
                    if(tip.hItem&&SendMessageW(list_,TVM_GETITEMW,0,reinterpret_cast<LPARAM>(&item))) text=label;
                }
                if(tip.pszText&&tip.cchTextMax>0) lstrcpynW(tip.pszText,text.c_str(),tip.cchTextMax);
            }
            return 0;
        }
        break;
    }
    case WM_COMMAND:{
        const auto id=LOWORD(w), notice=HIWORD(w);
        if(id==test_text||id==test_click) return 0;
        if(id==layout_id){if(notice==CBN_SELCHANGE)command(id);return 0;}
        if(notice==1&&!l){command(id);return 0;}
        if(notice==BN_CLICKED){
            if(id>=press_id&&id<=repeat_id){field_index_=id-press_id;refresh_status();}
            else if(id==preview_mute){
                preview_muted_=SendDlgItemMessageW(hwnd_,preview_mute,BM_GETCHECK,0,0)==BST_CHECKED;
                update_preview_settings();
            }
            else command(id);
        }
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
        begin_gesture({GET_X_LPARAM(l),GET_Y_LPARAM(l)},w,msg==WM_RBUTTONDOWN);
        return 0;
    case WM_MOUSEMOVE:
        if(gesture_!=Gesture::none) move_gesture({GET_X_LPARAM(l),GET_Y_LPARAM(l)});
        return 0;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
        if(gesture_!=Gesture::none&&(gesture_==Gesture::erase)==(msg==WM_RBUTTONUP)){
            move_gesture({GET_X_LPARAM(l),GET_Y_LPARAM(l)});
            finish_gesture();
        }
        return 0;
    case WM_CAPTURECHANGED:
        if(gesture_!=Gesture::none){
            gesture_=Gesture::none;
            stroke_.clear();
            refresh_status();
        }
        return 0;
    case WM_DROPFILES:drop_files(reinterpret_cast<HDROP>(w),false);return 0;
    case WM_CLOSE:if(close()) on_close_();return 0;
    case WM_NCDESTROY:{
        const auto window=hwnd_;
        hwnd_=nullptr;
        preview_({});
        if(shortcuts_) DestroyAcceleratorTable(shortcuts_);
        shortcuts_=nullptr;
        if(font_) DeleteObject(font_);
        font_=nullptr;
        for(const auto& font:key_fonts_) if(font.second) DeleteObject(font.second);
        key_fonts_.clear();
        BufferedPaintUnInit();
        controls_.clear();
        return DefWindowProcW(window,msg,w,l);
    }
    }
    return DefWindowProcW(hwnd_,msg,w,l);
}
}

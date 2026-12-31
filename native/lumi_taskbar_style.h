#pragma once
#include <string_view>
namespace lumi::style {
using View=std::wstring_view;
enum class Change { Leave, TransparentFill, WhiteText, WhiteIndicator };
enum class Root { Other, Taskbar, Tray };
struct Node {
    Root root=Root::Other;
    bool background=false;
    bool excluded=false;
    bool symbolHost=false;
};
struct Options { bool transparent=false,white=false,highContrast=false; };
// Diagnostics may report short names while VisualTreeHelper returns runtime classes.
inline View canonical(View type,View name){
    if(type==L"TaskbarFrame"||name==L"TaskbarFrame")return L"Taskbar.TaskbarFrame";
    if(type==L"SystemTrayFrame"||name==L"SystemTrayFrame")return L"SystemTray.SystemTrayFrame";
    if(type==L"TaskbarBackground"||name==L"TaskbarBackground")return L"Taskbar.TaskbarBackground";
    if(type==L"Rectangle")return L"Windows.UI.Xaml.Shapes.Rectangle";
    if(type==L"TextBlock")return L"Windows.UI.Xaml.Controls.TextBlock";
    return type;
}
// Match actual taskbar elements only. Never target the generic TextBlock type
// without a known name, or change the root theme inherited by flyouts.
inline Node child(Node parent,View type,View name){
    Node n=parent;
    if(type.find(L"Flyout")!=View::npos || type.find(L"Popup")!=View::npos ||
       name.find(L"Flyout")!=View::npos || name.find(L"Overflow")!=View::npos ||
       type.find(L"ToolTip")!=View::npos || type.find(L"Menu")!=View::npos)
        n.excluded=true;
    if(type==L"Taskbar.TaskbarFrame") n.root=Root::Taskbar;
    if(type==L"SystemTray.SystemTrayFrame") n.root=Root::Tray;
    if(type==L"Taskbar.TaskbarBackground" && n.root==Root::Taskbar)
        n.background=true;
    // Template grids can sit between the adaptive host and its text. A new
    // layer always resets the scope, especially Underlay and AccentOverlay.
    if(type==L"SystemTray.AdaptiveTextBlock" || type==L"AdaptiveTextBlock")
        n.symbolHost=n.root==Root::Tray && (name==L"Base" || name==L"LanguageInnerTextBlock");
    else if(type==L"SystemTray.LanguageTextIconContent" || type==L"SystemTray.InputIndicatorButton")
        n.symbolHost=n.root==Root::Tray;
    return n;
}
inline Change match(Node parent,View type,View name,Options o){
    if(o.highContrast || parent.excluded || parent.root==Root::Other)return Change::Leave;
    if(o.white && parent.root==Root::Taskbar && !parent.background &&
       type==L"Windows.UI.Xaml.Shapes.Rectangle" && name==L"RunningIndicator")
        return Change::WhiteIndicator;
    if(o.transparent && parent.background && parent.root==Root::Taskbar &&
       type==L"Windows.UI.Xaml.Shapes.Rectangle" &&
       (name==L"BackgroundFill"||name==L"BackgroundStroke"))return Change::TransparentFill;
    if(o.white && type==L"Windows.UI.Xaml.Controls.TextBlock" &&
       (name==L"TimeInnerTextBlock"||name==L"DateInnerTextBlock"||
        name==L"BatteryTextBlock"||name==L"LabelControl"||name==L"SearchBoxTextBlock"||
        (parent.root==Root::Tray&&name==L"LanguageInnerTextBlock")||
        (parent.symbolHost&&name==L"InnerTextBlock")))return Change::WhiteText;
    return Change::Leave;
}
}

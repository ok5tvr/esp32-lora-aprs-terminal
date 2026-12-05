#pragma once
namespace Ui::MenuGeometry {
constexpr int Width=296, Border=2, IconSize=32, IconX=8, TextX=52, TextWidth=216, ArrowX=275, ArrowWidth=12;
constexpr int InnerWidth=Width-2*Border;
constexpr int TitleHeight=22, DetailHeight=18;
constexpr int titleY(int h){return h>=54?5:0;}
constexpr int detailY(int h){return h>=54?28:23;}
constexpr int iconY(int h){return (h-2*Border-IconSize)/2;}
constexpr bool valid(int h){return IconX+IconSize<=TextX&&TextX+TextWidth<=ArrowX&&ArrowX+ArrowWidth<=InnerWidth&&titleY(h)+TitleHeight<=detailY(h)&&detailY(h)+DetailHeight<=h-2*Border&&iconY(h)>=0&&iconY(h)+IconSize<=h-2*Border;}
// Compact 46px submenu and 54px primary card use independent, fixed lines.
static_assert(valid(54)&&valid(46),"Menu card regions must not overlap");
}

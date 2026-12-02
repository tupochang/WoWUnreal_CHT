#include "SWowLoginOptions.h"
#include "WowLocalizedStrings.h"
#include "Misc/DelayedAutoRegister.h"
#include "../WowVRSupport.h"
#include "../WowVRComfort.h"
#include "WowTestControls.h"
#include "WowWindowStyle.h"
#include "Widgets/Layout/SWrapBox.h"
#include "WowFrameLayout.h"

#include "WowAudioManager.h"
#include "WowClientPreferences.h"
#include "../WowCursorManager.h"
#include "WowWotlkStyle.h"
#include "WowNativeWidgetStyle.h"
#include "Widgets/Layout/SScaleBox.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "UnrealClient.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SToolTip.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SWowPanelScrollBar.h"
#include "Mpq/MpqManager.h"
#include "Rendering/DrawElements.h"
#include "Engine/Texture2D.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Styling/SlateTypes.h"
#include "Framework/Application/SlateApplication.h"

// r418: the distance fog slider's saved value (Experimental > Weather and the settings app) is
// applied when the engine has started, so it holds from the first frame.
static FDelayedAutoRegisterHelper GWowDistanceFogRestore(EDelayedRegisterRunPhase::EndOfEngineInit, []()
{
    float Fog = 1.f;
    if (GConfig && GConfig->GetFloat(TEXT("WowUnreal.ClientPreferences"), TEXT("DistanceFog"), Fog, GGameUserSettingsIni) && FMath::IsFinite(Fog))
        if (IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(TEXT("wow.DistanceFog")))
            C->Set(FMath::Clamp(Fog, 0.f, 2.f), ECVF_SetByCode);
});

namespace
{
const FLinearColor LoginOptionsGold(1.0f, 0.82f, 0.10f, 1.0f);
const FLinearColor LoginOptionsText(0.92f, 0.90f, 0.84f, 1.0f);
const FLinearColor LoginOptionsRed(0.38f, 0.025f, 0.012f, 1.0f);

// Stefan (09.10): no grey anywhere - tooltips, dropdowns, check boxes, sliders and scroll bars
// use the chat window's black-and-gold look instead of Slate's default grey.
const FLinearColor OptionsEdge(.55f, .45f, .2f, .9f);
const FSlateBrush* WowDarkBrush()
{
    static const FSlateRoundedBoxBrush Brush(FLinearColor(0.f, 0.f, 0.f, .85f), 3.f, OptionsEdge, 1.f);
    return &Brush;
}
FSlateFontInfo OptFont(int32 Size = 11)
{
    return FWowWindowStyle::TitleFont(Size);
}
FString Loc(const TCHAR* En, const TCHAR* ZhCn, const TCHAR* ZhTw)
{
    return FWowLocalizedStrings::CustomUi(En, ZhCn, ZhTw);
}
FString LocG(const TCHAR* Key, const TCHAR* En, const TCHAR* ZhCn, const TCHAR* ZhTw)
{
    return FWowLocalizedStrings::Get().Global(Key, *FWowLocalizedStrings::CustomUi(En, ZhCn, ZhTw));
}
TSharedRef<SToolTip> WowTip(const FString& Text)
{
    return SNew(SToolTip).BorderImage(WowDarkBrush()).TextMargin(FMargin(8.f, 6.f))
        [ SNew(STextBlock).Text(FText::FromString(Text)).AutoWrapText(true).WrapTextAt(440.f)
            .Font(OptFont(11)).ColorAndOpacity(LoginOptionsText) ];
}
const FCheckBoxStyle* WowCheckStyle()
{
    // Stefan 11.10: the stock check box (OptionsCheckButtonTemplate) when the user's data has it;
    // the tick and hover highlight are painted by SWowCheckButton. Rebuilt when the art (re)loads.
    static FCheckBoxStyle Style = []
    {
        FCheckBoxStyle S = FCoreStyle::Get().GetWidgetStyle<FCheckBoxStyle>("Checkbox");
        // UE5's check box draws its own outlined box behind the image: with the stock art that was a
        // second, square border around UI-CheckBox-Up (Stefan 11.10). The art carries its own frame.
        static const FSlateNoResource NoBackground;
        S.SetBackgroundImage(NoBackground).SetBackgroundHoveredImage(NoBackground).SetBackgroundPressedImage(NoBackground);
        const FSlateRoundedBoxBrush Off(FLinearColor(0.f, 0.f, 0.f, .6f), 3.f, OptionsEdge, 1.f, FVector2f(18.f, 18.f));
        const FSlateRoundedBoxBrush OffHover(FLinearColor(.2f, .14f, .03f, .8f), 3.f, FWowWindowStyle::Gold(), 1.f, FVector2f(18.f, 18.f));
        const FSlateRoundedBoxBrush On(FLinearColor(1.f, .82f, .1f, 1.f), 3.f, FLinearColor(0.f, 0.f, 0.f, 1.f), 3.f, FVector2f(18.f, 18.f));
        S.SetUncheckedImage(Off).SetUncheckedHoveredImage(OffHover).SetUncheckedPressedImage(OffHover)
            .SetCheckedImage(On).SetCheckedHoveredImage(On).SetCheckedPressedImage(On)
            .SetUndeterminedImage(Off).SetUndeterminedHoveredImage(OffHover).SetUndeterminedPressedImage(OffHover);
        return S;
    }();
    // r721 (Stefan: "I pressed esc and went to Video, game crashed" - Assertion Index >= 0 in FUObjectArray from
    // SCheckBox painting inside SWowCheckButton): the stock-art brushes kept raw pointers to the UI-CheckBox
    // textures. When the window style resources were reset (UI reload) those textures were collected, but the
    // style was only rebuilt when a *different* Up texture appeared - not when it disappeared, and not when Down
    // changed or a new texture reused the old address. Weak pointers now notice all of that; without the art the
    // rounded fallback boxes come back.
    static const FCheckBoxStyle Fallback = Style;
    static TWeakObjectPtr<UTexture2D> BuiltUp, BuiltDown;
    static bool bBuiltFromArt = false;
    UTexture2D* Up = FWowWindowStyle::ControlTexture(TEXT("Interface\\Buttons\\UI-CheckBox-Up"));
    UTexture2D* Down = FWowWindowStyle::ControlTexture(TEXT("Interface\\Buttons\\UI-CheckBox-Down"));
    if (!Up && bBuiltFromArt)
    {
        Style = Fallback;
        bBuiltFromArt = false;
        BuiltUp.Reset(); BuiltDown.Reset();
    }
    if (Up && (!bBuiltFromArt || Up != BuiltUp.Get() || Down != BuiltDown.Get()))
    {
        BuiltUp = Up; BuiltDown = Down; bBuiltFromArt = true;
        auto Box = [](UTexture2D* Texture)
        {
            FSlateBrush Brush;
            Brush.SetResourceObject(Texture);
            Brush.ImageSize = FVector2D(28.f, 28.f);
            Brush.DrawAs = ESlateBrushDrawType::Image;
            return Brush;
        };
        const FSlateBrush Normal = Box(Up), Pushed = Box(Down ? Down : Up);
        Style.SetUncheckedImage(Normal).SetUncheckedHoveredImage(Normal).SetUncheckedPressedImage(Pushed)
            .SetCheckedImage(Normal).SetCheckedHoveredImage(Normal).SetCheckedPressedImage(Pushed)
            .SetUndeterminedImage(Normal).SetUndeterminedHoveredImage(Normal).SetUndeterminedPressedImage(Pushed);
        Style.SetPadding(FMargin(6.f, 0.f, 0.f, 0.f));
    }
    return &Style;
}
const FScrollBarStyle* WowScrollStyle()
{
    static const FScrollBarStyle Style = []
    {
        FScrollBarStyle S = FCoreStyle::Get().GetWidgetStyle<FScrollBarStyle>("ScrollBar");
        const FSlateRoundedBoxBrush Track(FLinearColor(0.f, 0.f, 0.f, .45f), 4.f);
        const FSlateRoundedBoxBrush Thumb(FLinearColor(.75f, .58f, .12f, 1.f), 4.f);
        const FSlateRoundedBoxBrush ThumbHot(FLinearColor(1.f, .82f, .1f, 1.f), 4.f);
        S.SetVerticalBackgroundImage(Track).SetHorizontalBackgroundImage(Track)
            .SetVerticalTopSlotImage(Track).SetVerticalBottomSlotImage(Track)
            .SetNormalThumbImage(Thumb).SetHoveredThumbImage(ThumbHot).SetDraggedThumbImage(ThumbHot);
        return S;
    }();
    return &Style;
}
// Stefan 11.10: UIPanelScrollBarTemplate (arrows, knob) at the right of every options page instead
// of Slate's gold bar.
TSharedRef<SWidget> WowScroll(const TSharedRef<SScrollBox>& Box)
{
    return SWowPanelScrollBar::Wrap(Box, 1.15f);
}
const FComboBoxStyle* WowComboStyle()
{
    static const FComboBoxStyle Style = []
    {
        FComboBoxStyle S = FCoreStyle::Get().GetWidgetStyle<FComboBoxStyle>("ComboBox");
        FComboButtonStyle Combo = S.ComboButtonStyle;
        const FSlateRoundedBoxBrush Normal(FLinearColor(0.f, 0.f, 0.f, .6f), 3.f, OptionsEdge, 1.f);
        const FSlateRoundedBoxBrush Hover(FLinearColor(.2f, .14f, .03f, .85f), 3.f, FWowWindowStyle::Gold(), 1.f);
        FButtonStyle Button = Combo.ButtonStyle;
        Button.SetNormal(Normal).SetHovered(Hover).SetPressed(Hover).SetDisabled(Normal);
        Combo.SetButtonStyle(Button);
        Combo.SetMenuBorderBrush(*WowDarkBrush());
        S.SetComboButtonStyle(Combo);
        return S;
    }();
    return &Style;
}
const FTableRowStyle* WowComboRowStyle()
{
    static const FTableRowStyle Style = []
    {
        FTableRowStyle S = FCoreStyle::Get().GetWidgetStyle<FTableRowStyle>("TableView.Row");
        const FSlateNoResource None;
        const FSlateColorBrush Hover(FLinearColor(.45f, .32f, .05f, .6f));
        const FSlateColorBrush Picked(FLinearColor(.6f, .42f, .05f, .85f));
        S.SetEvenRowBackgroundBrush(None).SetOddRowBackgroundBrush(None)
            .SetEvenRowBackgroundHoveredBrush(Hover).SetOddRowBackgroundHoveredBrush(Hover)
            .SetActiveBrush(Picked).SetActiveHoveredBrush(Picked).SetInactiveBrush(Picked).SetInactiveHoveredBrush(Picked)
            .SetSelectorFocusedBrush(None);
        return S;
    }();
    return &Style;
}

TSharedPtr<IToolTip> OptionTip(const FString& Key)
{
    if (Key == TEXT("instantquesttext")) return WowTip(Loc(TEXT("Quest and gossip text appears at once instead of word by word."), TEXT("立即显示任务和对话文本，而非逐字显示。"), TEXT("立即顯示任務與對話文字，而非逐字顯示。")));
    if (Key == TEXT("autoquestwatch")) return WowTip(Loc(TEXT("Newly accepted quests are put in the objectives tracker automatically."), TEXT("新接取的任务会自动加入任务追踪列表。"), TEXT("新接取的任務會自動加入任務追蹤清單。")));
    if (Key == TEXT("showquestlevel")) return WowTip(Loc(TEXT("Shows each quest's level in front of its title, in the quest log and the objectives tracker."), TEXT("在任务日志和任务追踪器中的任务标题前显示等级。"), TEXT("在任務日誌與任務追蹤器中的任務標題前顯示等級。")));
    if (Key == TEXT("autotrackzonequests")) return WowTip(Loc(TEXT("Also tracks every quest of the zone you are in; they leave the tracker when you leave the zone."), TEXT("自动追踪当前区域内的所有任务；离开该区域时自动取消追踪。"), TEXT("自動追蹤目前區域內的所有任務；離開該區域時自動取消追蹤。")));
    if (Key == TEXT("chatbubbles")) return WowTip(Loc(TEXT("Says, yells and NPC speech appear in a bubble over the speaker."), TEXT("普通对话、大喊与 NPC 语音将在角色头顶以聊天气泡显示。"), TEXT("一般對話、大喊與 NPC 語音將在角色頭頂以聊天氣泡顯示。")));
    if (Key == TEXT("chatbubblesparty")) return WowTip(Loc(TEXT("Party chat also appears in bubbles over your party members."), TEXT("小队聊天也在队友头顶以聊天气泡显示。"), TEXT("隊伍聊天也在隊友頭頂以聊天氣泡顯示。")));
    if (Key == TEXT("floatingcombattextdamage")) return WowTip(Loc(TEXT("Damage and healing numbers float up from your target."), TEXT("伤害和治疗数字从目标上方飘起显示。"), TEXT("傷害與治療數字從目標上方飄起顯示。")));
    if (Key == TEXT("combattextsum")) return WowTip(Loc(TEXT("Hits on the same target within 2 seconds are added up into one bigger number instead of many small ones."), TEXT("2 秒内对同一目标的多次命中将合并为一个更大的总伤害数字。"), TEXT("2 秒內對同一目標的多次命中將合併為一個更大的總傷害數字。")));
    if (Key == TEXT("combattextsumheals")) return WowTip(Loc(TEXT("Heals and resource gains you receive are added up into one number that keeps counting, like the damage option. They float downwards, into you."), TEXT("你获得的治疗和能量回复将合并为一个持续累加的数字并向下飘落。"), TEXT("你獲得的治療與資源回復將合併為一個持續累加的數字並向下飄落。")));
    if (Key == TEXT("combattextresource")) return WowTip(Loc(TEXT("Mana, rage, energy and runic power you gain from spells and effects float down over your character in the resource colour."), TEXT("法术或效果回复的法力、怒气、能量和符文能量将以对应颜色飘落显示。"), TEXT("法術或效果回復的法力、怒氣、能量與符能將以對應顏色飄落顯示。")));
    if (Key == TEXT("autolootdefault")) return WowTip(Loc(TEXT("Loot is taken automatically when you open a body or chest. Hold the Auto Loot Key (below) to see the loot window instead."), TEXT("拾取尸体或宝箱时自动拾取所有物品。按住下方的自动拾取按键可临时显示拾取窗口。"), TEXT("拾取屍體或寶箱時自動拾取所有物品。按住下方的自動拾取按鍵可暫時顯示拾取視窗。")));
    if (Key == TEXT("lootundermouse")) return WowTip(Loc(TEXT("The loot window opens at the mouse pointer instead of at the left side of the screen."), TEXT("拾取窗口在鼠标指针位置打开，而不是在屏幕左侧。"), TEXT("拾取視窗在滑鼠游標位置開啟，而非在畫面左側。")));
    if (Key == TEXT("actionbar3")) return WowTip(Loc(TEXT("Shows the extra action bar above the main bar, on the left."), TEXT("在主动作条左上方显示额外动作条。"), TEXT("在主快捷列左上方顯示額外快捷列。")));
    if (Key == TEXT("actionbar4")) return WowTip(Loc(TEXT("Shows the extra action bar above the main bar, on the right."), TEXT("在主动作条右上方显示额外动作条。"), TEXT("在主快捷列右上方顯示額外快捷列。")));
    if (Key == TEXT("actionbar5")) return WowTip(Loc(TEXT("Shows the vertical action bar at the right screen edge."), TEXT("在屏幕右侧边缘显示垂直动作条。"), TEXT("在畫面右側邊緣顯示垂直快捷列。")));
    if (Key == TEXT("actionbar6")) return WowTip(Loc(TEXT("Shows a second vertical action bar next to the right one. Like the original client it needs the Right Bar turned on."), TEXT("在右侧动作条旁显示第二条垂直动作条（需先启用右侧动作条）。"), TEXT("在右側快捷列旁顯示第二條垂直快捷列（需先啟用右側快捷列）。")));
    if (Key == TEXT("alwaysshowactionbars")) return WowTip(Loc(TEXT("Empty slots on your action bars stay visible, not only while you drag a spell or item."), TEXT("始终显示动作条上的空栏位，而不仅在拖动法术或物品时显示。"), TEXT("始終顯示快捷列上的空欄位，而不僅在拖曳法術或物品時顯示。")));
    if (Key == TEXT("showcooldowntime")) return WowTip(Loc(TEXT("Writes the remaining cooldown time on action buttons."), TEXT("在动作按钮上显示剩余冷却时间。"), TEXT("在快捷列按鈕上顯示剩餘冷卻時間。")));
    if (Key == TEXT("holdtorecast")) return WowTip(Loc(TEXT("Keep an action key held down and the spell is cast again as soon as it can be."), TEXT("按住技能快捷键不放即可在冷却就绪时连续施放。"), TEXT("按住技能快速鍵不放即可在冷卻就緒時連續施放。")));
    if (Key == TEXT("showtargetoftarget")) return WowTip(Loc(TEXT("Shows a small frame with your target's target, and your focus's target."), TEXT("显示目标的目标以及焦点目标的小框体。"), TEXT("顯示目標的目標以及焦點目標的小框架。")));
    if (Key == TEXT("playerstatustext")) return WowTip(Loc(TEXT("Writes the health and mana/rage/energy numbers on the player and target bars."), TEXT("在玩家和目标状态条上显示生命值与法力/怒气/能量数值。"), TEXT("在玩家與目標狀態條上顯示生命值與法力/怒氣/能量數值。")));
    if (Key == TEXT("statustextpercentage")) return WowTip(Loc(TEXT("Shows health and resources as percentages instead of numbers."), TEXT("以百分比而非具体数值显示生命值与资源。"), TEXT("以百分比而非具體數值顯示生命值與資源。")));
    if (Key == TEXT("tooltipatcursor")) return WowTip(Loc(TEXT("Tooltips appear next to the mouse pointer instead of in the bottom-right corner."), TEXT("鼠标提示跟随鼠标指针显示，而不是固定在右下角。"), TEXT("滑鼠提示跟隨滑鼠游標顯示，而非固定在右下角。")));
    if (Key == TEXT("weatherlens")) return WowTip(Loc(TEXT("Raindrops and melting snow run over the camera when you are outside in bad weather."), TEXT("在户外恶劣天气中，雨滴和融雪会在镜头上滑落。"), TEXT("在戶外惡劣天氣中，雨滴與融雪會在鏡頭上滑落。")));
    if (Key == TEXT("wetlens")) return WowTip(Loc(TEXT("Water drips run down the camera for a moment after you leave water."), TEXT("离开水面后镜头上会短暂出现水滴滑落效果。"), TEXT("離開水面後鏡頭上會短暫出現水滴滑落效果。")));
    if (Key == TEXT("frostlens")) return WowTip(Loc(TEXT("Frost grows in the corners of the view and the picture turns a little blue in cold places."), TEXT("在寒冷地区画面边缘会结霜并略微偏蓝。"), TEXT("在寒冷地區畫面邊緣會結霜並略微偏藍。")));
    if (Key == TEXT("satelliterecord")) return WowTip(Loc(TEXT("The first time you stand in a part of the world in daylight, it is photographed from above for the Satellite v2 world map."), TEXT("白天首次到达某片区域时自动俯拍，用于生成卫星 v2 世界地图。"), TEXT("白天首次到達某片區域時自動俯拍，用於生成衛星 v2 世界地圖。")));
    if (Key == TEXT("headlook")) return WowTip(Loc(TEXT("Your character turns its head towards your target, or where the camera looks when you have none."), TEXT("角色头部会转向目标；无目标时则看向镜头方向。"), TEXT("角色頭部會轉向目標；無目標時則看向鏡頭方向。")));
    if (Key == TEXT("soundenabled")) return WowTip(Loc(TEXT("Sound effects and ambient sounds on or off (music has its own toggle)."), TEXT("开启或关闭音效与环境音（音乐有独立开关）。"), TEXT("開啟或關閉音效與環境音（音樂有獨立開關）。")));
    if (Key == TEXT("soundinbackground")) return WowTip(Loc(TEXT("Keep playing sound when the game window is not in front."), TEXT("游戏窗口处于后台时继续播放声音。"), TEXT("遊戲視窗處於背景時繼續播放聲音。")));
    if (Key == TEXT("soundeffects")) return WowTip(Loc(TEXT("Spell, combat and interface sounds."), TEXT("法术、战斗与界面音效。"), TEXT("法術、戰鬥與介面音效。")));
    if (Key == TEXT("musicenabled")) return WowTip(Loc(TEXT("Zone music."), TEXT("区域背景音乐。"), TEXT("區域背景音樂。")));
    if (Key == TEXT("loopmusic")) return WowTip(Loc(TEXT("Music starts again when a track ends, instead of pausing until the next zone change."), TEXT("乐曲结束后立即循环播放，而不是等到切换区域。"), TEXT("樂曲結束後立即循環播放，而不是等到切換區域。")));
    if (Key == TEXT("ambientenabled")) return WowTip(Loc(TEXT("Background sounds of the world: wind, birds, water, crowds."), TEXT("世界环境音：风声、鸟鸣、水流、人群等。"), TEXT("世界環境音：風聲、鳥鳴、水流、人群等。")));
    if (Key == TEXT("moviesubtitles")) return WowTip(Loc(TEXT("Enables subtitles during the intro cinematic."), TEXT("在开场动画期间显示字幕。"), TEXT("在開場動畫期間顯示字幕。")));
    if (Key == TEXT("showhelm")) return WowTip(Loc(TEXT("Uncheck this box to hide your character's helm."), TEXT("取消勾选以隐藏角色头盔。"), TEXT("取消勾選以隱藏角色頭盔。")));
    if (Key == TEXT("showcloak")) return WowTip(Loc(TEXT("Uncheck this box to hide your character's cloak."), TEXT("取消勾选以隐藏角色披风。"), TEXT("取消勾選以隱藏角色披風。")));
    return TSharedPtr<IToolTip>();
}

// r388 (Stefan 16.10: the login screen's Options should look like the login screen - its blue
// buttons - and the in-game one like the game): set while the login screen's Options is built.
bool GWowOptionsGlueLook = false;

/** Glue-Panel-Button-Up/Down-Blue cropped like the login screen's buttons (SWowLoginWidget). */
const FButtonStyle* WowGlueButtonStyle()
{
    static FButtonStyle Style = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
    static UTexture2D* BuiltFrom = nullptr;
    UTexture2D* Up = FWowWindowStyle::ControlTexture(TEXT("Interface\\Glues\\Common\\Glue-Panel-Button-Up-Blue"));
    UTexture2D* Down = FWowWindowStyle::ControlTexture(TEXT("Interface\\Glues\\Common\\Glue-Panel-Button-Down-Blue"));
    if (!Up) return FWowWindowStyle::Button();
    if (BuiltFrom != Up)
    {
        BuiltFrom = Up;
        auto Brush = [](UTexture2D* Texture)
        {
            FSlateBrush Result;
            Result.SetResourceObject(Texture);
            Result.DrawAs = ESlateBrushDrawType::Image;
            Result.SetUVRegion(FBox2f(FVector2f(8.f / 256.f, 7.f / 64.f), FVector2f(138.f / 256.f, 37.f / 64.f)));
            return Result;
        };
        const FSlateBrush Normal = Brush(Up);
        FSlateBrush Hovered = Normal;
        Hovered.TintColor = FLinearColor(1.2f, 1.2f, 1.2f);
        Style.SetNormal(Normal).SetHovered(Hovered).SetDisabled(Normal).SetPressed(Down ? Brush(Down) : Normal);
        Style.SetNormalPadding(FMargin(4, 0)).SetPressedPadding(FMargin(4, 1, 4, 0));
    }
    return &Style;
}

TSharedRef<SWidget> MakeOptionButton(const FString& Label, FOnClicked OnClicked, const FString& Tip = FString())
{
    TSharedPtr<IToolTip> ToolTip;
    if (!Tip.IsEmpty()) ToolTip = WowTip(Tip);
	return SNew(SButton)
		.ButtonStyle(GWowOptionsGlueLook ? WowGlueButtonStyle() : FWowWindowStyle::Button()).HAlign(HAlign_Center)
		.ContentPadding(FMargin(10.0f, 6.0f))
        .ToolTip(ToolTip)
		.OnClicked(OnClicked)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Label))
			.Font(OptFont(12))
			.ColorAndOpacity(LoginOptionsGold)
		];
}
}

/** OptionsSliderTemplate (3.3.5): the UI-SliderBar backdrop (8-unit border, insets 3,3,6,6) with the
 *  UI-SliderBar-Button-Horizontal thumb; click or drag anywhere on the bar, the mouse wheel steps it.
 *  Optional Low/High captions under the ends like the template's Low and High font strings.
 *  In VR a step button at each end stays (press once for a small step, hold to keep moving): easier
 *  than dragging the small thumb with the VR pointer (Stefan 09.10). Stefan 11.10: "as WotLK as
 *  possible" - no step buttons on a monitor, the stock art instead of the gold rounded boxes. */
/** One wheel notch / arrow press: Step further, or as many Steps as it takes for the setting to change.
 *  Settings round their value (sizes to 5 %, UI scale to 1 %), so a single small step was rounded back
 *  and the wheel moved a slider once and then never again (Stefan 11.10). */
static void WowSliderStep(const TAttribute<float>& Value, const FOnFloatValueChanged& OnChanged, float Step, float Direction)
{
    if (!OnChanged.IsBound() || Direction == 0.f) return;
    const float Before = Value.Get();
    for (int32 Steps = 1; Steps <= 50; ++Steps)
    {
        const float Target = FMath::Clamp(Before + Direction * Step * Steps, 0.f, 1.f);
        OnChanged.Execute(Target);
        if (!Value.IsBound() || !FMath::IsNearlyEqual(Value.Get(), Before, 1e-4f) || Target <= 0.f || Target >= 1.f) return;
    }
}

class SWowSliderBar : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SWowSliderBar) : _Value(0.f), _StepSize(.02f) {}
        SLATE_ATTRIBUTE(float, Value)
        SLATE_ARGUMENT(float, StepSize)
        SLATE_EVENT(FOnFloatValueChanged, OnValueChanged)
    SLATE_END_ARGS()

    static constexpr float ArtScale = 1.25f; // design units -> this window's Slate units

    void Construct(const FArguments& Args)
    {
        Value = Args._Value;
        Step = Args._StepSize;
        OnChanged = Args._OnValueChanged;
        // Stefan 11.10: the percentage followed the drag but the knob stayed put. The value is a
        // plain bound attribute, which Slate's paint caching does not watch; repaint when it changes.
        PaintedValue = Value.Get();
        RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float)
        {
            const float Now = Value.Get();
            if (!FMath::IsNearlyEqual(Now, PaintedValue)) { PaintedValue = Now; Invalidate(EInvalidateWidgetReason::Paint); }
            return EActiveTimerReturnType::Continue;
        }));
    }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(144.f, 17.f) * ArtScale; }
    virtual bool SupportsKeyboardFocus() const override { return false; }

    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out,
        int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
    {
        const bool bEnabled = bParentEnabled && IsEnabled();
        const ESlateDrawEffect Effect = bEnabled ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect;
        const FVector2D Size = G.GetLocalSize();
        const float S = FMath::Min(ArtScale, float(Size.Y) / 17.f);
        const FColor Tint = Style.GetColorAndOpacityTint().ToFColor(true);
        UTexture2D* Background = FWowWindowStyle::ControlTexture(TEXT("Interface\\Buttons\\UI-SliderBar-Background"));
        UTexture2D* Border = FWowWindowStyle::ControlTexture(TEXT("Interface\\Buttons\\UI-SliderBar-Border"));
        UTexture2D* Thumb = FWowWindowStyle::ControlTexture(TEXT("Interface\\Buttons\\UI-SliderBar-Button-Horizontal"));
        // Bar: 17 units high, centred vertically.
        const float BarH = 17.f * S;
        const FVector2D BarPos(0.f, (Size.Y - BarH) * .5f), BarSize(Size.X, BarH);
        if (Background && Border)
        {
            // Background tiled 8 x 8 inside the insets (left 3, right 3, top 6, bottom 6).
            BackgroundBrush.SetResourceObject(Background);
            BackgroundBrush.ImageSize = FVector2D(8.f, 8.f) * S;
            BackgroundBrush.Tiling = ESlateBrushTileType::Both;
            BackgroundBrush.DrawAs = ESlateBrushDrawType::Image;
            const FVector2D InsetPos = BarPos + FVector2D(3.f, 6.f) * S;
            const FVector2D InsetSize = BarSize - FVector2D(6.f, 12.f) * S;
            if (InsetSize.X > 0 && InsetSize.Y > 0)
                FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(InsetSize), FSlateLayoutTransform(FVector2f(InsetPos))), &BackgroundBrush, Effect);
            // Border: the backdrop edge atlas, 8 pieces L,R,T,B,TL,TR,BL,BR (T and B stored rotated).
            BorderBrush.SetResourceObject(Border);
            BorderBrush.DrawAs = ESlateBrushDrawType::Image;
            const float E = FMath::Min(8.f * S, float(FMath::Min(BarSize.X, BarSize.Y)) * .5f);
            auto Piece = [&](int32 Index, FVector2D Pos, FVector2D Extent, bool bRotate)
            {
                if (Extent.X <= 0 || Extent.Y <= 0) return;
                FVector2f Min(Index / 8.f, 0.f), Max((Index + 1) / 8.f, 1.f);
                const FVector2f HalfTexel(.5f / Border->GetSizeX(), .5f / Border->GetSizeY());
                Min += HalfTexel; Max -= HalfTexel;
                const FVector2D P[4] = {Pos, Pos + FVector2D(Extent.X, 0), Pos + Extent, Pos + FVector2D(0, Extent.Y)};
                const FVector2f UV[4] = { bRotate ? FVector2f(Min.X, Max.Y) : Min, bRotate ? Min : FVector2f(Max.X, Min.Y),
                    bRotate ? FVector2f(Max.X, Min.Y) : Max, bRotate ? Max : FVector2f(Min.X, Max.Y) };
                TArray<FSlateVertex> Vertices;
                for (int32 V = 0; V < 4; ++V)
                    Vertices.Add(FSlateVertex::Make(G.GetAccumulatedRenderTransform(), FVector2f(P[V]), UV[V], Tint));
                const TArray<SlateIndex> Indices = {0, 1, 2, 0, 2, 3};
                FSlateDrawElement::MakeCustomVerts(Out, Layer + 1, BorderBrush.GetRenderingResource(), Vertices, Indices, nullptr, 0, 0, Effect);
            };
            const FVector2D O = BarPos, Z = BarSize;
            Piece(0, O + FVector2D(0, E), FVector2D(E, Z.Y - 2 * E), false);
            Piece(1, O + FVector2D(Z.X - E, E), FVector2D(E, Z.Y - 2 * E), false);
            Piece(2, O + FVector2D(E, 0), FVector2D(Z.X - 2 * E, E), true);
            Piece(3, O + FVector2D(E, Z.Y - E), FVector2D(Z.X - 2 * E, E), true);
            Piece(4, O, FVector2D(E, E), false);
            Piece(5, O + FVector2D(Z.X - E, 0), FVector2D(E, E), false);
            Piece(6, O + FVector2D(0, Z.Y - E), FVector2D(E, E), false);
            Piece(7, O + FVector2D(Z.X - E, Z.Y - E), FVector2D(E, E), false);
        }
        else
        {
            static const FSlateRoundedBoxBrush Bar(FLinearColor(0.f, 0.f, 0.f, .7f), 3.f, FLinearColor(.55f, .55f, .58f, 1.f), 1.f);
            FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(float(BarSize.X), 6.f * S),
                FSlateLayoutTransform(FVector2f(0.f, float(Size.Y * .5f - 3.f * S)))), &Bar, Effect);
        }
        // Thumb: 32 x 32 art, its visible knob about 16 wide; its centre travels between the bar's ends.
        const float ThumbSize = 32.f * S;
        const float Travel = FMath::Max(0.f, float(Size.X) - 16.f * S);
        const float CentreX = 8.f * S + Travel * FMath::Clamp(Value.Get(), 0.f, 1.f);
        const FVector2D ThumbPos(CentreX - ThumbSize * .5f, Size.Y * .5f - ThumbSize * .5f);
        if (Thumb)
        {
            ThumbBrush.SetResourceObject(Thumb);
            ThumbBrush.ImageSize = FVector2D(ThumbSize);
            ThumbBrush.DrawAs = ESlateBrushDrawType::Image;
            FSlateDrawElement::MakeBox(Out, Layer + 2, G.ToPaintGeometry(FVector2f(ThumbSize, ThumbSize), FSlateLayoutTransform(FVector2f(ThumbPos))), &ThumbBrush, Effect);
        }
        else
        {
            static const FSlateRoundedBoxBrush Knob(FLinearColor(.75f, .75f, .78f, 1.f), 3.f, FLinearColor::Black, 1.f);
            FSlateDrawElement::MakeBox(Out, Layer + 2, G.ToPaintGeometry(FVector2f(10.f * S, 18.f * S),
                FSlateLayoutTransform(FVector2f(CentreX - 5.f * S, float(Size.Y * .5f - 9.f * S)))), &Knob, Effect);
        }
        return Layer + 2;
    }

    void SetFromPointer(const FGeometry& G, const FVector2D& Screen)
    {
        const float S = FMath::Min(ArtScale, float(G.GetLocalSize().Y) / 17.f);
        const float Travel = FMath::Max(1.f, float(G.GetLocalSize().X) - 16.f * S);
        const float Local = float(G.AbsoluteToLocal(Screen).X) - 8.f * S;
        OnChanged.ExecuteIfBound(FMath::Clamp(Local / Travel, 0.f, 1.f));
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& Event) override
    {
        if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !IsEnabled()) return FReply::Unhandled();
        bDragging = true;
        SetFromPointer(G, Event.GetScreenSpacePosition());
        return FReply::Handled().CaptureMouse(SharedThis(this));
    }
    virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& Event) override
    {
        if (!bDragging || !HasMouseCapture()) return FReply::Unhandled();
        SetFromPointer(G, Event.GetScreenSpacePosition());
        return FReply::Handled();
    }
    virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override
    {
        bDragging = false;
        return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Unhandled();
    }
    virtual void OnMouseCaptureLost(const FCaptureLostEvent&) override { bDragging = false; }
    virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent& Event) override
    {
        // Stefan 11.10: scrolling the options page over a slider changed the setting. Like the
        // stock OptionsSliderTemplate, the wheel scrolls the page; Ctrl+wheel still steps a slider.
        if (!IsEnabled() || !Event.IsControlDown()) return FReply::Unhandled();
        WowSliderStep(Value, OnChanged, Step, Event.GetWheelDelta() > 0.f ? 1.f : -1.f);
        Invalidate(EInvalidateWidgetReason::Paint);
        return FReply::Handled();
    }
    virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const override
    {
        return FCursorReply::Cursor(EMouseCursor::Default);
    }

private:
    TAttribute<float> Value;
    float Step = .02f;
    FOnFloatValueChanged OnChanged;
    bool bDragging = false;
    float PaintedValue = 0.f;
    mutable FSlateBrush BackgroundBrush, BorderBrush, ThumbBrush;
};

class SWowStepSlider : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SWowStepSlider) : _Value(0.f), _StepSize(.02f) {}
        SLATE_ATTRIBUTE(float, Value)
        SLATE_ARGUMENT(float, StepSize)
        SLATE_EVENT(FOnFloatValueChanged, OnValueChanged)
        /** OptionsSliderTemplate's Low / High captions under the ends ("50%", "200%"). */
        SLATE_ARGUMENT(FString, LowText)
        SLATE_ARGUMENT(FString, HighText)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Value = Args._Value;
        Step = Args._StepSize;
        OnChanged = Args._OnValueChanged;
        auto Arrow = [this](const TCHAR* Label, float Direction) -> TSharedRef<SWidget>
        {
            return SNew(SButton).Tag(FName(TEXT("WowRepeat"))).ButtonStyle(FWowWindowStyle::Button()).ContentPadding(FMargin(9.f, 1.f)).IsFocusable(false)
                .Visibility_Lambda([]() { return FWowVRSupport::IsActive() ? EVisibility::Visible : EVisibility::Collapsed; })
                .OnPressed_Lambda([this, Direction]() { StartHold(Direction); })
                .OnReleased_Lambda([this]() { HoldDirection = 0.f; })
                [ SNew(STextBlock).Text(FText::FromString(Label)).Font(FCoreStyle::GetDefaultFontStyle("Bold", 14)).ColorAndOpacity(LoginOptionsGold) ];
        };
        // GameFontHighlightSmall: white, small.
        auto Caption = [](const FString& Text, ETextJustify::Type Justify) -> TSharedRef<SWidget>
        {
            return SNew(STextBlock).Text(FText::FromString(Text)).Justification(Justify)
                .Font(FWowWindowStyle::TitleFont(10)).ColorAndOpacity(FLinearColor::White)
                .ShadowOffset(FVector2D(1.f, 1.f)).ShadowColorAndOpacity(FLinearColor::Black);
        };
        const bool bCaptions = !Args._LowText.IsEmpty() || !Args._HighText.IsEmpty();
        ChildSlot
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[ Arrow(TEXT("<"), -1.f) ]
                + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
                [ SNew(SWowSliderBar).Value(Value).StepSize(Step).OnValueChanged(OnChanged) ]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)[ Arrow(TEXT(">"), 1.f) ]
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(2.f, 0.f, 2.f, 0.f)
            [
                SNew(SHorizontalBox).Visibility(bCaptions ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed)
                + SHorizontalBox::Slot().FillWidth(1.f)[ Caption(Args._LowText, ETextJustify::Left) ]
                + SHorizontalBox::Slot().FillWidth(1.f)[ Caption(Args._HighText, ETextJustify::Right) ]
            ]
        ];
    }

private:
    void Nudge(float Direction)
    {
        WowSliderStep(Value, OnChanged, Step, Direction);
    }
    void StartHold(float Direction)
    {
        Nudge(Direction);
        HoldDirection = Direction;
        HoldStart = FSlateApplication::Get().GetCurrentTime();
        if (!RepeatTimer.IsValid())
            RepeatTimer = RegisterActiveTimer(.06f, FWidgetActiveTimerDelegate::CreateSP(this, &SWowStepSlider::Repeat));
    }
    EActiveTimerReturnType Repeat(double Now, float)
    {
        // Stop when released (also if the release happened off the button).
        if (HoldDirection == 0.f || !FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton))
        {
            HoldDirection = 0.f;
            RepeatTimer.Reset();
            return EActiveTimerReturnType::Stop;
        }
        if (Now - HoldStart > .4) Nudge(HoldDirection);
        return EActiveTimerReturnType::Continue;
    }

    TAttribute<float> Value;
    float Step = .02f;
    FOnFloatValueChanged OnChanged;
    float HoldDirection = 0.f;
    double HoldStart = 0.0;
    TSharedPtr<FActiveTimerHandle> RepeatTimer;
};

/** OptionsCheckButtonTemplate (3.3.5): UI-CheckBox-Up / -Down, the -Highlight added on hover and the
 *  -Check (or -Check-Disabled) drawn over the box when ticked. SCheckBox draws one image per state,
 *  so the box comes from the style and the tick and highlight are painted on top here. */
class SWowCheckButton : public SCheckBox
{
public:
    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Clip,
        FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
    {
        int32 Top = SCheckBox::OnPaint(Args, G, Clip, Out, Layer, InWidgetStyle, bParentEnabled);
        const bool bEnabled = bParentEnabled && IsEnabled();
        const float BoxSize = WowCheckBoxSize;
        const FVector2f BoxPos(0.f, float(G.GetLocalSize().Y - BoxSize) * .5f);
        const FPaintGeometry BoxGeometry = G.ToPaintGeometry(FVector2f(BoxSize, BoxSize), FSlateLayoutTransform(BoxPos));
        if (bEnabled && IsHovered())
            if (UTexture2D* Highlight = FWowWindowStyle::ControlTexture(TEXT("Interface\\Buttons\\UI-CheckBox-Highlight")))
            {
                HighlightBrush.SetResourceObject(Highlight);
                HighlightBrush.DrawAs = ESlateBrushDrawType::Image;
                // alphaMode="ADD": premultiplied blend with zero alpha adds the colour.
                FSlateDrawElement::MakeBox(Out, ++Top, BoxGeometry, &HighlightBrush,
                    ESlateDrawEffect::PreMultipliedAlpha | ESlateDrawEffect::IgnoreTextureAlpha, FLinearColor(1.f, 1.f, 1.f, 0.f));
            }
        if (IsChecked())
            if (UTexture2D* Check = FWowWindowStyle::ControlTexture(bEnabled ? TEXT("Interface\\Buttons\\UI-CheckBox-Check") : TEXT("Interface\\Buttons\\UI-CheckBox-Check-Disabled")))
            {
                CheckBrush.SetResourceObject(Check);
                CheckBrush.DrawAs = ESlateBrushDrawType::Image;
                FSlateDrawElement::MakeBox(Out, ++Top, BoxGeometry, &CheckBrush);
            }
        return Top;
    }

    static constexpr float WowCheckBoxSize = 28.f; // 26-unit template, this window's scale

private:
    mutable FSlateBrush HighlightBrush, CheckBrush;
};

void SWowLoginOptions::Construct(const FArguments& InArgs)
{
	AudioManager = InArgs._AudioManager;
	OnClose = InArgs._OnClose;
    OnArtworkChanged = InArgs._OnArtworkChanged;
    GWowOptionsGlueLook = OnArtworkChanged.IsBound(); // r388: the login screen's Options
    ArtworkOptions = InArgs._ArtworkOptions;
    OnInterfaceOptionChanged=InArgs._OnInterfaceOptionChanged;
    WeatherPreviewOptions = {
        MakeShared<FString>(Loc(TEXT("Automatic (current weather source)"), TEXT("自动（当前天气源）"), TEXT("自動（目前天氣來源）"))),
        MakeShared<FString>(Loc(TEXT("Clear"), TEXT("晴朗"), TEXT("晴朗"))),
        MakeShared<FString>(Loc(TEXT("Overcast"), TEXT("阴天"), TEXT("陰天"))),
        MakeShared<FString>(Loc(TEXT("Rain"), TEXT("下雨"), TEXT("下雨"))),
        MakeShared<FString>(Loc(TEXT("Thunderstorm"), TEXT("雷暴"), TEXT("雷雨"))),
        MakeShared<FString>(Loc(TEXT("Snow"), TEXT("下雪"), TEXT("下雪"))),
        MakeShared<FString>(Loc(TEXT("Blizzard"), TEXT("暴风雪"), TEXT("暴風雪"))),
        MakeShared<FString>(Loc(TEXT("Sandstorm"), TEXT("沙尘暴"), TEXT("沙塵暴"))),
        MakeShared<FString>(Loc(TEXT("Ash"), TEXT("火山灰"), TEXT("火山灰"))),
        MakeShared<FString>(Loc(TEXT("Fog"), TEXT("大雾"), TEXT("濃霧"))),
        MakeShared<FString>(Loc(TEXT("Mixed (checkboxes below)"), TEXT("混合（下方勾选）"), TEXT("混合（下方勾選）")))
    };
	PopulateDisplayOptions();

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			// The screen dimmer behind the options: not in VR, where it darkened every panel.
			.BorderBackgroundColor_Lambda([]() { return FLinearColor(0.0f, 0.0f, 0.0f, FWowVRSupport::IsActive() ? 0.0f : 0.62f); })
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
            [SNew(SBox)
			.WidthOverride(780.0f)
			.HeightOverride(680.0f)
			[
				SNew(SWowWindowFrame)
				.Padding(8.0f)
				[
					SNew(SBorder)
					.BorderImage(FWowWindowStyle::Background())
					.BorderBackgroundColor(FLinearColor::White)
					.Padding(18.0f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 0.0f, 0.0f, 12.0f)
						[
							SNew(STextBlock)
							.Text(FText::FromString(FWowLocalizedStrings::Get().Glue(TEXT("OPTIONS"), *Loc(TEXT("Options"), TEXT("选项"), TEXT("選項")))))
							.Font(FWowNativeWidgetStyle::Heading(22))
							.ColorAndOpacity(LoginOptionsGold)
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 0.0f, 0.0f, 14.0f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(4.0f, 0.0f)
							[
								MakeOptionButton(LocG(TEXT("VIDEOOPTIONS_MENU"), TEXT("Video"), TEXT("视频"), TEXT("影像")), FOnClicked::CreateSP(this, &SWowLoginOptions::ShowVideoPage))
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(4.0f, 0.0f)
							[
								MakeOptionButton(LocG(TEXT("SOUNDOPTIONS_MENU"), TEXT("Sound"), TEXT("声音"), TEXT("聲音")), FOnClicked::CreateSP(this, &SWowLoginOptions::ShowSoundPage))
							]
                            + SHorizontalBox::Slot().AutoWidth().Padding(4.0f,0.0f)
                            [SNew(SBox).Visibility(OnArtworkChanged.IsBound()?EVisibility::Collapsed:EVisibility::Visible)
                                [MakeOptionButton(LocG(TEXT("UIOPTIONS_MENU"), TEXT("Interface"), TEXT("界面"), TEXT("介面")),FOnClicked::CreateLambda([this](){SetActivePage(2);return FReply::Handled();}))]]
                            + SHorizontalBox::Slot().AutoWidth().Padding(2,0)
                            [MakeOptionButton(Loc(TEXT("Experimental"), TEXT("实验功能"), TEXT("實驗功能")),FOnClicked::CreateLambda([this](){SetActivePage(4);return FReply::Handled();}))]
                            + SHorizontalBox::Slot().AutoWidth().Padding(2,0)
                            [SNew(SBox).Visibility_Lambda([](){return WowTestControls::Enabled()?EVisibility::Visible:EVisibility::Collapsed;})
                                [MakeOptionButton(Loc(TEXT("Test"), TEXT("测试"), TEXT("測試")),FOnClicked::CreateLambda([this](){SetActivePage(3);return FReply::Handled();}))]]
						]
						+ SVerticalBox::Slot().FillHeight(1.0f)
						[
							SAssignNew(SectionSwitcher, SWidgetSwitcher)
							.WidgetIndex(0)
							+ SWidgetSwitcher::Slot()[BuildVideoPage()]
							+ SWidgetSwitcher::Slot()[BuildSoundPage()]
                            + SWidgetSwitcher::Slot()[OnArtworkChanged.IsBound() ? SNullWidget::NullWidget : BuildInterfacePage()]
                            + SWidgetSwitcher::Slot()[WowTestControls::Enabled()?BuildTestPage():SNullWidget::NullWidget]
                            + SWidgetSwitcher::Slot()[BuildExperimentalPage()]
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 14.0f, 0.0f, 0.0f)
						[
							SNew(SHorizontalBox)
                            + SHorizontalBox::Slot().AutoWidth().Padding(4,0)
                            [MakeOptionButton(LocG(TEXT("APPLY"), TEXT("Apply"), TEXT("应用"), TEXT("套用")), FOnClicked::CreateSP(this, &SWowLoginOptions::ApplyVideoSettings))]
                            + SHorizontalBox::Slot().AutoWidth().Padding(4,0)
                            [MakeOptionButton(LocG(TEXT("CLOSE"), TEXT("Close"), TEXT("关闭"), TEXT("關閉")), FOnClicked::CreateSP(this, &SWowLoginOptions::CloseOptions))]
						]
					]
				]
			]
		]]
	];
}

void SWowLoginOptions::SetActivePage(int32 PageIndex)
{
	if (SectionSwitcher.IsValid())
	{
		SectionSwitcher->SetActiveWidgetIndex(OnArtworkChanged.IsBound() && PageIndex == 2 ? 0 : ((PageIndex == 3 && !WowTestControls::Enabled()) ? 0 : FMath::Clamp(PageIndex, 0, 4)));
	}
}

void SWowLoginOptions::Tick(
	const FGeometry& AllottedGeometry,
	const double InCurrentTime,
	const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	SyncActiveDisplayState();
    if (!WowTestControls::Enabled() && SectionSwitcher.IsValid() && SectionSwitcher->GetActiveWidgetIndex()==3) SetActivePage(0);
}

void SWowLoginOptions::SyncActiveDisplayState()
{
	if (!GEngine || !GEngine->GameViewport || !GEngine->GameViewport->Viewport)
	{
		return;
	}

	const FIntPoint ActiveResolution = GEngine->GameViewport->Viewport->GetSizeXY();
	const int32 ActiveWindowMode = static_cast<int32>(
		GEngine->GameViewport->Viewport->GetWindowMode());
	if (ActiveResolution.X <= 0 || ActiveResolution.Y <= 0)
	{
		return;
	}

	// Alt+Enter changes the live viewport immediately. Keep the options page in
	// sync with that live state instead of continuing to display the resolution
	// that happened to be loaded from GameUserSettings when the widget opened.
	if (ActiveResolution != LastObservedResolution || ActiveWindowMode != LastObservedWindowMode)
	{
		// A resize/Alt+Enter may refresh the observed state, but must not
		// discard a user's selection before Apply.
		if (!bPendingDisplayChange)
		{
			PendingResolution = ActiveResolution;
			PendingWindowMode = ActiveWindowMode;
		}
		LastObservedResolution = ActiveResolution;
		LastObservedWindowMode = ActiveWindowMode;
	}
}

void SWowLoginOptions::PopulateDisplayOptions()
{
	UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (Settings)
	{
		Settings->LoadSettings(false);
		PendingResolution = Settings->GetScreenResolution();
		PendingWindowMode = static_cast<int32>(Settings->GetFullscreenMode());
		PendingQuality = Settings->GetOverallScalabilityLevel();
		PendingQuality = PendingQuality < 0 ? 2 : FMath::Clamp(PendingQuality, 0, 4);
		float NormalizedScale = 1.0f;
		float MinimumScale = 50.0f;
		float MaximumScale = 100.0f;
		Settings->GetResolutionScaleInformationEx(
			NormalizedScale, PendingResolutionScale, MinimumScale, MaximumScale);
		bPendingVSync = Settings->IsVSyncEnabled();
	}
	SyncActiveDisplayState();
    if (GConfig) GConfig->GetBool(TEXT("WowUnreal.ClientPreferences"), TEXT("LoginUseMods"), bPendingLoginMods, GGameUserSettingsIni);
	PendingRefreshRate = FMath::Max(30, FWowClientPreferences::GetPreferredRefreshRate());
	bPendingDepthOfField = FWowClientPreferences::IsDepthOfFieldEnabled();
    PendingDepthOfFieldStrength = FWowClientPreferences::GetDepthOfFieldStrength();
	bPendingVolumetricFog = FWowClientPreferences::IsVolumetricFogEnabled();
	bPendingLumen = FWowClientPreferences::IsLumenEnabled();
	bPendingHardwareRayTracing = FWowClientPreferences::IsHardwareRayTracingEnabled();
	bPendingMotionBlur = FWowClientPreferences::IsMotionBlurEnabled();
    bPendingDarkerLighting = FWowClientPreferences::IsDarkerRealisticLightingEnabled();
    bPendingEntityCollision = FWowClientPreferences::IsNpcAndPlayerCollisionEnabled();
    bPendingFirstPerson = FWowClientPreferences::IsFirstPersonImmersionEnabled();
    bPendingHelmetView = FWowClientPreferences::IsFirstPersonHelmetViewEnabled();

	bPendingFrameGeneration = FWowClientPreferences::IsFrameGenerationEnabled();
	bPendingPerformanceTimings = FWowClientPreferences::ArePerformanceTimingsEnabled();
	bPendingPerformanceRenderingStatus = FWowClientPreferences::IsPerformanceRenderingStatusEnabled();
	PendingAntiAliasingMethod = FWowClientPreferences::GetAntiAliasingMethod();
	PendingFsrQualityMode = FWowClientPreferences::GetFsrQualityMode();
    PendingDlssQualityMode=FWowClientPreferences::GetDlssQualityMode();
    PendingNvidiaFGMode=FWowClientPreferences::GetNvidiaFrameGenerationMode();
    bDlssAvailable=FWowClientPreferences::IsDlssAvailable();
    bNvidiaFGAvailable=FWowClientPreferences::IsNvidiaFrameGenerationAvailable();
    NvidiaFGModes=FWowClientPreferences::GetNvidiaFrameGenerationModes();
    for (int32 Mode : NvidiaFGModes) NvidiaFGOptions.Add(MakeShared<FString>(FWowClientPreferences::GetNvidiaFrameGenerationModeLabel(Mode)));
    if (!NvidiaFGModes.Contains(PendingNvidiaFGMode) && !NvidiaFGModes.IsEmpty()) PendingNvidiaFGMode=NvidiaFGModes[0];
	bFsrAvailable = IConsoleManager::Get().FindConsoleVariable(TEXT("r.FidelityFX.FSR.Enabled")) != nullptr;
	bFrameGenerationAvailable =
		IConsoleManager::Get().FindConsoleVariable(TEXT("r.FidelityFX.FI.Enabled")) != nullptr ||
		bNvidiaFGAvailable;

	TSet<FString> UniqueResolutions;
	TSet<int32> UniqueRates;
	FScreenResolutionArray NativeModes;
	if (RHIGetAvailableResolutions(NativeModes, false))
	{
		NativeModes.Sort([](const FScreenResolutionRHI& A, const FScreenResolutionRHI& B)
		{
			if (A.Width != B.Width) return A.Width < B.Width;
			if (A.Height != B.Height) return A.Height < B.Height;
			return A.RefreshRate < B.RefreshRate;
		});
		for (const FScreenResolutionRHI& Mode : NativeModes)
		{
			if (Mode.Width < 1024 || Mode.Height < 720) continue;
			UniqueResolutions.Add(FString::Printf(TEXT("%u x %u"), Mode.Width, Mode.Height));
			if (Mode.RefreshRate >= 30) UniqueRates.Add(static_cast<int32>(Mode.RefreshRate));
		}
	}
	UniqueResolutions.Add(FString::Printf(TEXT("%d x %d"), PendingResolution.X, PendingResolution.Y));
	if (UniqueRates.IsEmpty())
	{
		for (const int32 Rate : { 60, 75, 120, 144, 165, 240 }) UniqueRates.Add(Rate);
	}
	UniqueRates.Add(PendingRefreshRate);

	TArray<FString> SortedResolutions = UniqueResolutions.Array();
	SortedResolutions.Sort([](const FString& A, const FString& B)
	{
		auto Area = [](const FString& Value)
		{
			FString Left, Right;
			Value.Split(TEXT(" x "), &Left, &Right);
			return FCString::Atoi(*Left) * FCString::Atoi(*Right);
		};
		return Area(A) < Area(B);
	});
	for (const FString& Value : SortedResolutions) ResolutionOptions.Add(MakeShared<FString>(Value));

	TArray<int32> SortedRates = UniqueRates.Array();
	SortedRates.Sort();
	for (const int32 Rate : SortedRates)
	{
		RefreshRateOptions.Add(MakeShared<FString>(FString::Printf(TEXT("%d Hz"), Rate)));
	}

	WindowModeOptions = {
		MakeShared<FString>(Loc(TEXT("Fullscreen"), TEXT("全屏"), TEXT("全螢幕"))),
		MakeShared<FString>(Loc(TEXT("Borderless Window"), TEXT("无边框窗口"), TEXT("無邊框視窗"))),
		MakeShared<FString>(Loc(TEXT("Windowed"), TEXT("窗口模式"), TEXT("視窗模式")))
	};
	QualityOptions = {
		MakeShared<FString>(Loc(TEXT("Low"), TEXT("低"), TEXT("低"))),
		MakeShared<FString>(Loc(TEXT("Medium"), TEXT("中"), TEXT("中"))),
		MakeShared<FString>(Loc(TEXT("High"), TEXT("高"), TEXT("高"))),
		MakeShared<FString>(Loc(TEXT("Epic"), TEXT("极高"), TEXT("極高"))),
		MakeShared<FString>(Loc(TEXT("Cinematic"), TEXT("电影级"), TEXT("電影級")))
	};
	AntiAliasingOptions = {
		MakeShared<FString>(Loc(TEXT("Off"), TEXT("关闭"), TEXT("關閉"))),
		MakeShared<FString>(TEXT("FXAA")),
		MakeShared<FString>(TEXT("TAA")),
		MakeShared<FString>(TEXT("TSR")),
		MakeShared<FString>(bFsrAvailable
			? Loc(TEXT("AMD FSR 4.1 (Auto)"), TEXT("AMD FSR 4.1（自动）"), TEXT("AMD FSR 4.1（自動）"))
			: Loc(TEXT("AMD FSR Upscaling (plugin not installed)"), TEXT("AMD FSR 超采样（未安装插件）"), TEXT("AMD FSR 超採樣（未安裝外掛）"))),
        MakeShared<FString>(bDlssAvailable ? TEXT("NVIDIA DLSS 4.5") : Loc(TEXT("NVIDIA DLSS (unavailable)"), TEXT("NVIDIA DLSS（不可用）"), TEXT("NVIDIA DLSS（無法使用）"))),
        MakeShared<FString>(bDlssAvailable ? TEXT("NVIDIA DLAA") : Loc(TEXT("NVIDIA DLAA (unavailable)"), TEXT("NVIDIA DLAA（不可用）"), TEXT("NVIDIA DLAA（無法使用）")))
	};
    DlssQualityOptions={
        MakeShared<FString>(Loc(TEXT("Quality"), TEXT("质量"), TEXT("品質"))),
        MakeShared<FString>(Loc(TEXT("Balanced"), TEXT("平衡"), TEXT("平衡"))),
        MakeShared<FString>(Loc(TEXT("Performance"), TEXT("性能"), TEXT("效能"))),
        MakeShared<FString>(Loc(TEXT("Ultra Performance"), TEXT("超级性能"), TEXT("極致效能")))
    };
	FsrQualityOptions = {
		MakeShared<FString>(Loc(TEXT("Native AA"), TEXT("原生抗锯齿"), TEXT("原生抗鋸齒"))),
		MakeShared<FString>(Loc(TEXT("Quality"), TEXT("质量"), TEXT("品質"))),
		MakeShared<FString>(Loc(TEXT("Balanced"), TEXT("平衡"), TEXT("平衡"))),
		MakeShared<FString>(Loc(TEXT("Performance"), TEXT("性能"), TEXT("效能"))),
		MakeShared<FString>(Loc(TEXT("Ultra Performance"), TEXT("超级性能"), TEXT("極致效能")))
	};
}

TSharedRef<SWidget> SWowLoginOptions::MakeComboRow(
	const FString& Label,
	const TArray<TSharedPtr<FString>>* Options,
	TFunction<void(TSharedPtr<FString>)> OnSelected,
	TAttribute<FText> CurrentText)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.45f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(FText::FromString(Label)).Font(OptFont()).ColorAndOpacity(LoginOptionsText)
		]
		+ SHorizontalBox::Slot().FillWidth(0.55f)
		[
			SNew(SComboBox<TSharedPtr<FString>>)
			.ComboBoxStyle(WowComboStyle())
			.ItemStyle(WowComboRowStyle())
			.OptionsSource(Options)
			.OnGenerateWidget_Lambda([](TSharedPtr<FString> Item)
			{
				return SNew(STextBlock)
					.Text(Item.IsValid() ? FText::FromString(*Item) : FText::GetEmpty())
					.Font(OptFont())
					.ColorAndOpacity(LoginOptionsText);
			})
			.OnSelectionChanged_Lambda([OnSelected](TSharedPtr<FString> Item, ESelectInfo::Type)
			{
				if (Item.IsValid()) OnSelected(Item);
			})
			[
				SNew(STextBlock).Text(CurrentText).Font(OptFont()).ColorAndOpacity(LoginOptionsGold)
			]
		];
}

TSharedRef<SWidget> SWowLoginOptions::BuildVideoPage()
{
	return WowScroll(SNew(SScrollBox).ScrollBarStyle(WowScrollStyle()).ScrollBarThickness(FVector2D(12.f, 12.f)).ConsumeMouseWheel(EConsumeMouseWheel::Always)
		+ SScrollBox::Slot().Padding(6.0f)
		[
			SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0,5)
            [ArtworkOptions.IsValid() ? ArtworkOptions.ToSharedRef() : SNullWidget::NullWidget]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 5)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .Visibility(OnArtworkChanged.IsBound() ? EVisibility::Visible : EVisibility::Collapsed)
                .IsChecked_Lambda([this] { return bPendingLoginMods ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
                .OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bPendingLoginMods = State == ECheckBoxState::Checked; })
                .ToolTip(WowTip(Loc(TEXT("Use installed HD/custom login artwork when available. Otherwise use original artwork."), TEXT("有安装高清或自定义登录背景时优先使用，否则使用原版背景。"), TEXT("有安裝高畫質或自訂登入背景時優先使用，否則使用原版背景。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("HD / custom login background"), TEXT("高清 / 自定义登录背景"), TEXT("高畫質 / 自訂登入背景")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 5.0f)
			[
				MakeComboRow(Loc(TEXT("Display Mode"), TEXT("显示模式"), TEXT("顯示模式")), &WindowModeOptions,
					[this](TSharedPtr<FString> Item) { PendingWindowMode = WindowModeOptions.IndexOfByKey(Item); bPendingDisplayChange = true; },
					TAttribute<FText>::CreateLambda([this]()
					{
						return WindowModeOptions.IsValidIndex(PendingWindowMode)
							? FText::FromString(*WindowModeOptions[PendingWindowMode]) : FText::GetEmpty();
					}))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 5.0f)
			[
				MakeComboRow(LocG(TEXT("RESOLUTION"), TEXT("Resolution"), TEXT("分辨率"), TEXT("解析度")), &ResolutionOptions,
					[this](TSharedPtr<FString> Item)
					{
						FString Width, Height;
						if (Item->Split(TEXT(" x "), &Width, &Height))
						{
							PendingResolution = FIntPoint(FCString::Atoi(*Width), FCString::Atoi(*Height));
							// Borderless always occupies the desktop. Selecting a smaller
							// window size must also select a mode that can honor it.
							if (PendingWindowMode == EWindowMode::WindowedFullscreen)
								PendingWindowMode = EWindowMode::Windowed;
							bPendingDisplayChange = true;
						}
					},
					TAttribute<FText>::CreateLambda([this]()
					{
						return FText::FromString(FString::Printf(TEXT("%d x %d"), PendingResolution.X, PendingResolution.Y));
					}))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 5.0f)
			[
				MakeComboRow(LocG(TEXT("REFRESH_RATE"), TEXT("Refresh Rate"), TEXT("刷新率"), TEXT("螢幕更新率")), &RefreshRateOptions,
					[this](TSharedPtr<FString> Item) { PendingRefreshRate = FCString::Atoi(**Item); },
					TAttribute<FText>::CreateLambda([this]()
					{
						return FText::FromString(FString::Printf(TEXT("%d Hz"), PendingRefreshRate));
					}))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f)
			[
				SNew(SWowCheckButton).Style(WowCheckStyle())
				.IsChecked_Lambda([this]() { return bPendingVSync ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bPendingVSync = State == ECheckBoxState::Checked; })
				.ToolTip(WowTip(Loc(
					TEXT("Tear-free. With G-Sync/FreeSync on in the driver the monitor follows the frame rate. Without it VSync is used, and briefly released when frames run slow instead of halving to 30 fps."),
					TEXT("消除画面撕裂。若显卡驱动启用了 G-Sync/FreeSync，显示器将跟随帧率同步；否则启用垂直同步。"),
					TEXT("消除畫面撕裂。若顯示卡驅動啟用了 G-Sync/FreeSync，螢幕將跟隨幀率同步；否則啟用垂直同步。"))))
				[
					SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Sync: G-Sync / FreeSync, VSync fallback"), TEXT("画面同步：G-Sync / FreeSync（回退垂直同步）"), TEXT("畫面同步：G-Sync / FreeSync（退回垂直同步）")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 5.0f)
			[
				MakeComboRow(Loc(TEXT("Graphics Quality"), TEXT("画质预设"), TEXT("畫質預設")), &QualityOptions,
					[this](TSharedPtr<FString> Item) { PendingQuality = QualityOptions.IndexOfByKey(Item); },
					TAttribute<FText>::CreateLambda([this]()
					{
						return QualityOptions.IsValidIndex(PendingQuality)
							? FText::FromString(*QualityOptions[PendingQuality]) : FText::GetEmpty();
					}))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 5.0f)
			[
				MakeComboRow(Loc(TEXT("Anti-Aliasing / Upscaler"), TEXT("抗锯齿 / 超分辨率"), TEXT("抗鋸齒 / 超解析度")), &AntiAliasingOptions,
					[this](TSharedPtr<FString> Item)
					{
						const int32 Selected = AntiAliasingOptions.IndexOfByKey(Item);
						if (Selected>=0 && (Selected!=4 || bFsrAvailable) && (Selected<5 || bDlssAvailable)) PendingAntiAliasingMethod = Selected;
					},
					TAttribute<FText>::CreateLambda([this]()
					{
						return AntiAliasingOptions.IsValidIndex(PendingAntiAliasingMethod)
							? FText::FromString(*AntiAliasingOptions[PendingAntiAliasingMethod]) : FText::GetEmpty();
					}))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 5.0f)
			[
                SNew(SBox).Visibility_Lambda([this]() { return PendingAntiAliasingMethod==4 ? EVisibility::Visible : EVisibility::Collapsed; })
                [MakeComboRow(Loc(TEXT("AMD FSR Quality"), TEXT("AMD FSR 质量"), TEXT("AMD FSR 品質")), &FsrQualityOptions,
					[this](TSharedPtr<FString> Item)
					{
						PendingFsrQualityMode = FsrQualityOptions.IndexOfByKey(Item);
					},
					TAttribute<FText>::CreateLambda([this]()
					{
						return FsrQualityOptions.IsValidIndex(PendingFsrQualityMode)
							? FText::FromString(*FsrQualityOptions[PendingFsrQualityMode]) : FText::GetEmpty();
					}))]
			]
            + SVerticalBox::Slot().AutoHeight().Padding(0,5)
            [SNew(SBox).Visibility_Lambda([this]() { return PendingAntiAliasingMethod==5 ? EVisibility::Visible : EVisibility::Collapsed; })
                [MakeComboRow(Loc(TEXT("NVIDIA DLSS Quality"), TEXT("NVIDIA DLSS 质量"), TEXT("NVIDIA DLSS 品質")), &DlssQualityOptions,
                    [this](TSharedPtr<FString> Item) { PendingDlssQualityMode=DlssQualityOptions.IndexOfByKey(Item)+1; },
                    TAttribute<FText>::CreateLambda([this]() { return FText::FromString(*DlssQualityOptions[FMath::Clamp(PendingDlssQualityMode-1,0,3)]); }))]]

			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 12.0f, 0.0f, 2.0f)
			[
				SNew(STextBlock)
				.Font(OptFont())
				.Text_Lambda([this]() { return PendingAntiAliasingMethod>=4
					? FText::FromString(PendingAntiAliasingMethod==6
						? Loc(TEXT("Render Scale: 100% (DLAA)"), TEXT("渲染比例：100% (DLAA)"), TEXT("渲染比例：100% (DLAA)"))
						: Loc(TEXT("Render Scale: controlled by upscaler quality"), TEXT("渲染比例：由超分辨率质量模式控制"), TEXT("渲染比例：由超解析度品質模式控制")))
					: FText::FromString(FString::Printf(TEXT("%s: %.0f%%"), *Loc(TEXT("Render Scale"), TEXT("渲染比例"), TEXT("渲染比例")), PendingResolutionScale)); })
				.ColorAndOpacity(LoginOptionsText)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SWowStepSlider).LowText(TEXT("50%")).HighText(TEXT("150%"))
                .IsEnabled_Lambda([this]() { return PendingAntiAliasingMethod<4; })
                .ToolTip(WowTip(Loc(TEXT("DLSS, DLAA and FSR control their render resolution through the selected quality mode."), TEXT("DLSS、DLAA 与 FSR 会根据所选质量模式自动控制渲染分辨率。"), TEXT("DLSS、DLAA 與 FSR 會根據所選品質模式自動控制渲染解析度。"))))
				.Value_Lambda([this]() { return (PendingResolutionScale - 50.0f) / 100.0f; })
				.OnValueChanged_Lambda([this](float Value) { PendingResolutionScale = 50.0f + Value * 100.0f; })
			]
            + SVerticalBox::Slot().AutoHeight().Padding(0.0f, 12.0f, 0.0f, 2.0f)
            [
                SNew(STextBlock)
                .Font(OptFont())
                .Text_Lambda([]() { return FText::FromString(FString::Printf(TEXT("%s: %.0f%%"),
                    FWowClientPreferences::IsVrUiMode()
                        ? *Loc(TEXT("UI Scale (VR headset)"), TEXT("界面缩放（VR 头显）"), TEXT("介面縮放（VR 頭戴裝置）"))
                        : *LocG(TEXT("UI_SCALE"), TEXT("UI Scale"), TEXT("界面缩放"), TEXT("介面縮放")),
                    FWowClientPreferences::GetUIScale() * 100.0f)); })
                .ColorAndOpacity(LoginOptionsText)
            ]
            + SVerticalBox::Slot().AutoHeight()
            [
                SNew(SWowStepSlider).LowText(TEXT("64%")).HighText(TEXT("150%"))
                .Value_Lambda([]() { return (FWowClientPreferences::GetUIScale() - 0.64f) / 0.86f; })
                .OnValueChanged_Lambda([](float Value) { FWowClientPreferences::SetUIScale(FMath::RoundToFloat((0.64f + Value * 0.86f) * 100.0f) / 100.0f); })
                .ToolTip(WowTip(Loc(TEXT("Size of the whole game interface. The monitor and the VR headset each have their own value. 64-150 %: 64-100 % like the original client, above 100 % larger than it (the default bars may then not fit on smaller screens). The interface reloads a moment after you let go."), TEXT("整个游戏界面的缩放比例（显示器与 VR 头显分别保存）。松开滑块后界面会自动重载。"), TEXT("整個遊戲介面的縮放比例（螢幕與 VR 頭戴裝置分別儲存）。放開滑桿後介面會自動重載。"))))
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0,12,0,2)
            [SNew(STextBlock).Font(OptFont()).ColorAndOpacity(LoginOptionsText)
                .Text_Lambda([](){return FText::FromString(FString::Printf(TEXT("%s: %.2f"), *LocG(TEXT("GAMMA"), TEXT("Gamma"), TEXT("伽马值"), TEXT("伽瑪值")), FWowClientPreferences::GetGamma()));})]
            + SVerticalBox::Slot().AutoHeight()
            [SNew(SWowStepSlider).Value_Lambda([](){return (FWowClientPreferences::GetGamma()-1.6f)/1.4f;})
                .OnValueChanged_Lambda([](float V){FWowClientPreferences::SetGamma(1.6f+V*1.4f);})
                .ToolTip(WowTip(Loc(TEXT("Adjust screen brightness. Higher is brighter. Saved immediately; default 2.20."), TEXT("调节画面亮度，数值越高越亮。立即保存，默认值 2.20。"), TEXT("調整畫面亮度，數值越高越亮。立即儲存，預設值 2.20。"))))]
            + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0,4)
            [MakeOptionButton(Loc(TEXT("Reset Gamma"), TEXT("重置伽马值"), TEXT("重設伽瑪值")),
                FOnClicked::CreateLambda([](){FWowClientPreferences::SetGamma(2.2f);return FReply::Handled();}))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 14.0f, 0.0f, 5.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Loc(TEXT("Advanced"), TEXT("高级"), TEXT("進階"))))
				.Font(OptFont(13))
				.ColorAndOpacity(LoginOptionsGold)
			]

            + SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsEnabled_Lambda([]() { return true; })
                .IsChecked_Lambda([this]() { return bPendingVolumetricFog && true ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
                .OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bPendingVolumetricFog = State == ECheckBoxState::Checked; })
                .ToolTip(WowTip(Loc(TEXT("Light rays and depth in fog. Press Apply."), TEXT("开启雾效光束与体积深度效果。需点击应用。"), TEXT("開啟霧效光束與體積深度效果。需點擊套用。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Volumetric Fog"), TEXT("体积雾"), TEXT("體積霧")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]

            + SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsEnabled_Lambda([]() { return FWowClientPreferences::IsLumenAvailable(); })
                .IsChecked_Lambda([this]() { return bPendingLumen && FWowClientPreferences::IsLumenAvailable() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
                .OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bPendingLumen = State == ECheckBoxState::Checked; })
                .ToolTip(WowTip(FWowClientPreferences::IsLumenAvailable()
                    ? Loc(TEXT("Light bounce and reflections. Imported scenery may have incomplete lighting. Press Apply."), TEXT("开启 Lumen 动态全局光照与反射。需点击应用。"), TEXT("開啟 Lumen 動態全域光照與反射。需點擊套用。"))
                    : Loc(TEXT("Not supported by the current renderer or graphics hardware."), TEXT("当前渲染器或显卡硬件不支持此项。"), TEXT("目前渲染器或顯示卡硬體不支援此項。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Lumen lighting and reflections (experimental)"), TEXT("Lumen 光照与反射（实验）"), TEXT("Lumen 光照與反射（實驗）")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]

            + SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsEnabled_Lambda([]() { return FWowClientPreferences::IsHardwareRayTracingAvailable(); })
                .IsChecked_Lambda([this]() { return bPendingHardwareRayTracing && FWowClientPreferences::IsHardwareRayTracingAvailable() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
                .OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bPendingHardwareRayTracing = State == ECheckBoxState::Checked; })
                .ToolTip(WowTip(FWowClientPreferences::IsHardwareRayTracingAvailable()
                    ? Loc(TEXT("Ray-traced shadows. Also uses hardware ray tracing for Lumen when both options are enabled. Press Apply."), TEXT("开启硬件光线追踪阴影；与 Lumen 同时开启时也会用于全局光照。需点击应用。"), TEXT("開啟硬體光線追蹤陰影；與 Lumen 同時開啟時也會用於全域光照。需點擊套用。"))
                    : Loc(TEXT("Not supported by the current renderer or graphics hardware."), TEXT("当前渲染器或显卡硬件不支持此项。"), TEXT("目前渲染器或顯示卡硬體不支援此項。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Hardware Ray Tracing"), TEXT("硬件光线追踪"), TEXT("硬體光線追蹤")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f)
			[
				SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Loc(TEXT("Blurs fast movement on screen. Press Apply."), TEXT("快速移动视角时产生动态模糊。需点击应用。"), TEXT("快速移動視角時產生動態模糊。需點擊套用。"))))
				.IsChecked_Lambda([this]() { return bPendingMotionBlur ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bPendingMotionBlur = State == ECheckBoxState::Checked; })
				[
					SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Motion Blur (off by default)"), TEXT("动态模糊（默认关闭）"), TEXT("動態模糊（預設關閉）")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f)
			[
				SNew(SWowCheckButton).Style(WowCheckStyle())
				// Off while the headset is on: the VR mode forces frame generation off, and switching it
				// during VR crashed FSR when VR ended (Claude-Perf r196).
				.IsEnabled_Lambda([this]() { return bFrameGenerationAvailable && !FWowVRSupport::IsActive() && !FWowVRSupport::IsFrameGenerationBlockedUntilRestart(); })
				.IsChecked_Lambda([this]() { return bPendingFrameGeneration ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bPendingFrameGeneration = State == ECheckBoxState::Checked; })
				.ToolTip(WowTip(bFrameGenerationAvailable
					? Loc(TEXT("Uses NVIDIA DLSS Frame Generation where supported, otherwise AMD Frame Generation with FSR selected. Only one provider runs at a time. Not available while the VR headset is on; after a VR session, restart the game to use frame generation again."), TEXT("启用 NVIDIA DLSS 或 AMD FSR 帧生成以提升流畅度。VR 模式下不可用。"), TEXT("啟用 NVIDIA DLSS 或 AMD FSR 補幀以提升流暢度。VR 模式下無法使用。"))
					: Loc(TEXT("No compatible frame-generation plugin is installed."), TEXT("未安装兼容的帧生成插件。"), TEXT("未安裝相容的補幀外掛。"))))
				[
					SNew(STextBlock)
					.Font(OptFont())
					.Text(FText::FromString(bFrameGenerationAvailable
						? (bNvidiaFGAvailable
							? Loc(TEXT("NVIDIA DLSS Frame Generation"), TEXT("NVIDIA DLSS 帧生成"), TEXT("NVIDIA DLSS 影格生成"))
							: Loc(TEXT("AMD Frame Generation (requires FSR)"), TEXT("AMD 帧生成（需启用 FSR）"), TEXT("AMD 影格生成（需啟用 FSR）")))
						: Loc(TEXT("Frame Generation (unavailable)"), TEXT("帧生成（不可用）"), TEXT("影格生成（無法使用）"))))
					.ColorAndOpacity(bFrameGenerationAvailable ? LoginOptionsText : FLinearColor(0.42f, 0.42f, 0.42f, 1.0f))
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f)
			[
				SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Loc(TEXT("AMD Anti-Lag 2: lowers the delay between your mouse/keys and the picture on supported AMD cards."), TEXT("AMD Anti-Lag 2：在支持的 AMD 显卡上降低输入延迟。"), TEXT("AMD Anti-Lag 2：在支援的 AMD 顯示卡上降低輸入延遲。"))))
					.IsChecked_Lambda([]()
						{
							return FWowClientPreferences::IsAntiLag2Enabled() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
						})
					.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
						{
							const bool bNewState = (State == ECheckBoxState::Checked);
							FWowClientPreferences::SetAntiLag2Enabled(bNewState);
						})
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("AMD Anti-Lag 2"))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)
				]
			]
            + SVerticalBox::Slot().AutoHeight().Padding(0,5)
            [SNew(SBox).Visibility(bNvidiaFGAvailable ? EVisibility::Visible : EVisibility::Collapsed)
                .IsEnabled_Lambda([this]() { return bPendingFrameGeneration; })
                [MakeComboRow(Loc(TEXT("NVIDIA Frame Generation Mode"), TEXT("NVIDIA 帧生成模式"), TEXT("NVIDIA 影格生成模式")), &NvidiaFGOptions,
                    [this](TSharedPtr<FString> Item) { const int32 I=NvidiaFGOptions.IndexOfByKey(Item); if (NvidiaFGModes.IsValidIndex(I)) PendingNvidiaFGMode=NvidiaFGModes[I]; },
                    TAttribute<FText>::CreateLambda([this]() { return FText::FromString(FWowClientPreferences::GetNvidiaFrameGenerationModeLabel(PendingNvidiaFGMode)); }))]]

			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f)
			[
				SNew(SWowCheckButton).Style(WowCheckStyle())
				.IsChecked_Lambda([this]() { return bPendingPerformanceTimings ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bPendingPerformanceTimings = State == ECheckBoxState::Checked; })
				.ToolTip(WowTip(Loc(TEXT("Adds Game, Render, RHI and GPU frame times to the CTRL+R FPS display."), TEXT("在 CTRL+R 帧率显示中添加 Game、Render、RHI 与 GPU 帧耗时。"), TEXT("在 CTRL+R 幀率顯示中加入 Game、Render、RHI 與 GPU 幀耗時。"))))
				[
					SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Show CPU/GPU frame timings"), TEXT("显示 CPU/GPU 帧耗时"), TEXT("顯示 CPU/GPU 幀耗時")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f)
			[
				SNew(SWowCheckButton).Style(WowCheckStyle())
				.IsChecked_Lambda([this]() { return bPendingPerformanceRenderingStatus ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bPendingPerformanceRenderingStatus = State == ECheckBoxState::Checked; })
				.ToolTip(WowTip(Loc(TEXT("Adds upscaler, frame generation, frame limit and VSync state to the CTRL+R FPS display."), TEXT("在 CTRL+R 帧率显示中添加超分辨率、帧生成、帧率上限与垂直同步状态。"), TEXT("在 CTRL+R 幀率顯示中加入超解析度、影格生成、幀率上限與垂直同步狀態。"))))
				[
					SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Show rendering feature status"), TEXT("显示渲染特性状态"), TEXT("顯示渲染特性狀態")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)
				]
			]
		]);
}

TSharedRef<SWidget> SWowLoginOptions::MakeVolumeSlider(
	const FString& Label, float InitialValue, TFunction<void(float)> OnChanged)
{
	TSharedPtr<STextBlock> ValueText;
	// The knob follows the live value (Stefan 11.10: it was given the starting value only, so the
	// percentage moved while the knob stayed where the window opened).
	TSharedRef<float> Current = MakeShared<float>(InitialValue);
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 2.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SNew(STextBlock).Text(FText::FromString(Label)).Font(OptFont()).ColorAndOpacity(LoginOptionsText)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SAssignNew(ValueText, STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(InitialValue * 100.0f))))
				.Font(OptFont())
				.ColorAndOpacity(LoginOptionsGold)
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SWowStepSlider).LowText(TEXT("0%")).HighText(TEXT("100%"))
			.ToolTip(WowTip(Label + Loc(TEXT(" volume, 0 to 100 %."), TEXT("音量（0% - 100%）。"), TEXT("音量（0% - 100%）。"))))
			.Value_Lambda([Current]() { return *Current; })
			.OnValueChanged_Lambda([OnChanged, ValueText, Current](float Value)
			{
				*Current = Value;
				OnChanged(Value);
				if (ValueText.IsValid())
					ValueText->SetText(FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Value * 100.0f))));
			})
		];
}

TSharedRef<SWidget> SWowLoginOptions::BuildSoundPage()
{
    auto Rows=SNew(SVerticalBox);
    auto Toggle=[&](const TCHAR* Key,const FString& Label)
    {
        const FString Name(Key);
        Rows->AddSlot().AutoHeight().Padding(0,6)
        [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(OptionTip(Name))
          .IsChecked_Lambda([Name](){return FWowClientPreferences::GetWorldOption(Name)?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
          .OnCheckStateChanged_Lambda([Name](ECheckBoxState State){FWowClientPreferences::SetWorldOption(Name,State==ECheckBoxState::Checked);})
          [SNew(STextBlock).Text(FText::FromString(Label)).Font(OptFont()).ColorAndOpacity(LoginOptionsGold)]];
    };
    Toggle(TEXT("soundenabled"), LocG(TEXT("ENABLE_SOUND"), TEXT("Enable Sound"), TEXT("开启声音"), TEXT("開啟聲音")));
    Rows->AddSlot().AutoHeight()[MakeVolumeSlider(LocG(TEXT("MASTER_VOLUME"), TEXT("Master Volume"), TEXT("主音量"), TEXT("主音量")),FWowClientPreferences::GetMasterVolume(),[this](float V)
    { FWowClientPreferences::SetMasterVolume(V); if(AudioManager.IsValid()) AudioManager->SetMasterVolume(V); })];
    Toggle(TEXT("soundinbackground"), LocG(TEXT("ENABLE_BGSOUND"), TEXT("Sound in Background"), TEXT("后台播放声音"), TEXT("背景播放聲音")));
    Toggle(TEXT("soundeffects"), LocG(TEXT("ENABLE_SOUNDFX"), TEXT("Sound Effects"), TEXT("音效"), TEXT("音效")));
    Rows->AddSlot().AutoHeight()[MakeVolumeSlider(LocG(TEXT("SOUND_VOLUME"), TEXT("Effects Volume"), TEXT("音效音量"), TEXT("音效音量")),FWowClientPreferences::GetSfxVolume(),[this](float V)
    { FWowClientPreferences::SetSfxVolume(V); if(AudioManager.IsValid()) AudioManager->SetSfxVolume(V); })];
    Toggle(TEXT("musicenabled"), LocG(TEXT("ENABLE_MUSIC"), TEXT("Music"), TEXT("音乐"), TEXT("音樂")));
    Rows->AddSlot().AutoHeight()[MakeVolumeSlider(LocG(TEXT("MUSIC_VOLUME"), TEXT("Music Volume"), TEXT("音乐音量"), TEXT("音樂音量")),FWowClientPreferences::GetMusicVolume(),[this](float V)
    { FWowClientPreferences::SetMusicVolume(V); if(AudioManager.IsValid()) AudioManager->SetMusicVolume(V); })];
    Toggle(TEXT("loopmusic"), LocG(TEXT("ENABLE_MUSIC_LOOPING"), TEXT("Loop Music"), TEXT("循环播放音乐"), TEXT("循環播放音樂")));
    Toggle(TEXT("ambientenabled"), LocG(TEXT("ENABLE_AMBIENCE"), TEXT("Ambient Sounds"), TEXT("环境音效"), TEXT("環境音效")));
    Rows->AddSlot().AutoHeight()[MakeVolumeSlider(LocG(TEXT("AMBIENCE_VOLUME"), TEXT("Ambience Volume"), TEXT("环境音量"), TEXT("環境音量")),FWowClientPreferences::GetAmbienceVolume(),[this](float V)
    { FWowClientPreferences::SetAmbienceVolume(V); if(AudioManager.IsValid()) AudioManager->SetAmbienceVolume(V); })];
    // r222 (Stefan 11.10): the intro movie (the expansion trailer, or a custom server's own movie at the
    // same path) before the first character select. Race intros for new characters always play.
    static TArray<TSharedPtr<FString>> IntroMovieNames;
    IntroMovieNames = {
        MakeShared<FString>(Loc(TEXT("Every time"), TEXT("每次登录"), TEXT("每次登入"))),
        MakeShared<FString>(Loc(TEXT("First time only"), TEXT("仅首次"), TEXT("僅首次"))),
        MakeShared<FString>(Loc(TEXT("Never"), TEXT("从不"), TEXT("從不")))
    };
    Toggle(TEXT("moviesubtitles"), LocG(TEXT("CINEMATIC_SUBTITLES"), TEXT("Cinematic Subtitles"), TEXT("动画字幕"), TEXT("動畫字幕"))); // r223
    Rows->AddSlot().AutoHeight().Padding(0,10,0,2)
    [MakeComboRow(Loc(TEXT("Intro Movie"), TEXT("开场动画"), TEXT("開場動畫")),&IntroMovieNames,
        [](TSharedPtr<FString> Item){const int32 Mode=IntroMovieNames.IndexOfByPredicate([&Item](const TSharedPtr<FString>& N){return *N==*Item;});
          if(Mode!=INDEX_NONE) FWowClientPreferences::SetIntroMovieMode(Mode);},
        TAttribute<FText>::CreateLambda([](){return FText::FromString(*IntroMovieNames[FWowClientPreferences::GetIntroMovieMode()]);}))];
    Rows->AddSlot().AutoHeight().Padding(0,2)
    [SNew(STextBlock).AutoWrapText(true).Font(OptFont()).ColorAndOpacity(LoginOptionsText)
      .Text(FText::FromString(Loc(
          TEXT("The expansion intro movie (or a server's own movie) plays before character select. A new character's race introduction always plays. Esc, Space, Enter or a click skips a movie."),
          TEXT("资料片开场动画会在进入角色选择前播放。新建角色的种族介绍动画始终播放。按 Esc、空格、回车或点击鼠标可跳过。"),
          TEXT("資料片開場動畫會在進入角色選擇前播放。新建角色的種族介紹動畫始終播放。按 Esc、空白鍵、Enter 或點擊滑鼠可略過。"))))];
    Rows->AddSlot().AutoHeight().Padding(0,14)
    [SNew(STextBlock).Text(FText::FromString(Loc(
        TEXT("Changes are saved immediately. Loop Music keeps music continuous; turn it off for pauses between tracks."),
        TEXT("所有声音设置会立即保存。开启循环播放可让音乐连续播放；关闭则曲目间会有停顿。"),
        TEXT("所有聲音設定會立即儲存。開啟循環播放可讓音樂連續播放；關閉則曲目間會有停頓。")))).Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)];
    return WowScroll(SNew(SScrollBox).ScrollBarStyle(WowScrollStyle()).ScrollBarThickness(FVector2D(12.f, 12.f)).ConsumeMouseWheel(EConsumeMouseWheel::Always)+SScrollBox::Slot()[Rows]);
}

FReply SWowLoginOptions::ShowVideoPage()
{
	if (SectionSwitcher.IsValid()) SectionSwitcher->SetActiveWidgetIndex(0);
	return FReply::Handled();
}

FReply SWowLoginOptions::ShowSoundPage()
{
	if (SectionSwitcher.IsValid()) SectionSwitcher->SetActiveWidgetIndex(1);
	return FReply::Handled();
}

FReply SWowLoginOptions::ApplyVideoSettings()
{
    FWowClientPreferences::SuspendFrameGeneration();
	if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		if (PendingWindowMode == EWindowMode::WindowedFullscreen)
			PendingResolution = Settings->GetDesktopResolution();
		Settings->SetFullscreenMode(static_cast<EWindowMode::Type>(FMath::Clamp(PendingWindowMode, 0, 2)));
		Settings->SetScreenResolution(PendingResolution);
		Settings->SetVSyncEnabled(bPendingVSync);
		Settings->SetOverallScalabilityLevel(FMath::Clamp(PendingQuality, 0, 4));
		Settings->SetResolutionScaleValueEx(FMath::Clamp(PendingResolutionScale, 50.0f, 150.0f));
		Settings->SetFrameRateLimit(static_cast<float>(PendingRefreshRate));
		Settings->ApplySettings(false);
		Settings->ConfirmVideoMode();
		Settings->SaveSettings();
		bPendingDisplayChange = false;
		// The resize request is asynchronous. Do not replace the just-saved
		// selection with the previous frame's viewport dimensions here.
	}
    if (OnArtworkChanged.IsBound() && GConfig)
    {
        bool bPrevious = false;
        GConfig->GetBool(TEXT("WowUnreal.ClientPreferences"), TEXT("LoginUseMods"), bPrevious, GGameUserSettingsIni);
        if (bPrevious != bPendingLoginMods)
        {
            GConfig->SetBool(TEXT("WowUnreal.ClientPreferences"), TEXT("LoginUseMods"), bPendingLoginMods, GGameUserSettingsIni);
            GConfig->Flush(false, GGameUserSettingsIni);
            OnArtworkChanged.Execute();
        }
    }
	FWowClientPreferences::SetPreferredRefreshRate(PendingRefreshRate);
	FWowClientPreferences::SetDepthOfFieldEnabled(bPendingDepthOfField);
    FWowClientPreferences::SetDepthOfFieldStrength(PendingDepthOfFieldStrength);
	FWowClientPreferences::SetVolumetricFogEnabled(bPendingVolumetricFog);
	FWowClientPreferences::SetLumenEnabled(bPendingLumen);
	FWowClientPreferences::SetHardwareRayTracingEnabled(bPendingHardwareRayTracing);
	FWowClientPreferences::SetMotionBlurEnabled(bPendingMotionBlur);
    FWowClientPreferences::SetDarkerRealisticLightingEnabled(bPendingDarkerLighting);
    FWowClientPreferences::SetNpcAndPlayerCollisionEnabled(bPendingEntityCollision);
    FWowClientPreferences::SetFirstPersonImmersionEnabled(bPendingFirstPerson);
    FWowClientPreferences::SetFirstPersonHelmetViewEnabled(bPendingHelmetView);

	FWowClientPreferences::SetAntiAliasingMethod(PendingAntiAliasingMethod);
	FWowClientPreferences::SetFsrQualityMode(PendingFsrQualityMode);
    FWowClientPreferences::SetDlssQualityMode(PendingDlssQualityMode);
    FWowClientPreferences::SetNvidiaFrameGenerationMode(PendingNvidiaFGMode);
	FWowClientPreferences::SetFrameGenerationEnabled(
		bFrameGenerationAvailable && bPendingFrameGeneration);
	FWowClientPreferences::SetPerformanceTimingsEnabled(bPendingPerformanceTimings);
	FWowClientPreferences::SetPerformanceRenderingStatusEnabled(bPendingPerformanceRenderingStatus);
	FWowClientPreferences::ApplyAdvancedVideoPreferences();
	if (IConsoleVariable* TargetRefresh = IConsoleManager::Get().FindConsoleVariable(TEXT("RHI.TargetRefreshRate")))
	{
		TargetRefresh->Set(PendingRefreshRate, ECVF_SetByGameSetting);
	}
	return FReply::Handled();
}

FReply SWowLoginOptions::CloseOptions()
{
	OnClose.ExecuteIfBound();
	return FReply::Handled();
}

TSharedRef<SWidget> SWowLoginOptions::BuildInterfacePage()
{
    // Wrath-style Interface Options (Stefan 10.10: "a more WOTLK options menu"): a category list on
    // the left (gold names; the selected one white on a soft gold bar like a selected quest log row - Stefan 11.10: no blue), the page on the right with
    // its title and a one-line description under it, both in a dark inset panel.
    auto Pages=SNew(SWidgetSwitcher);
    auto Categories=SNew(SVerticalBox);
    auto AddPage=[&](const FString& Label, const FString& Subtext)
    {
        const int32 Index=Pages->GetNumWidgets();
        Categories->AddSlot().AutoHeight()
        [SNew(SButton).ButtonStyle(FCoreStyle::Get(),"NoBorder").ContentPadding(0).Cursor(EMouseCursor::Hand)
          .OnClicked_Lambda([Pages,Index](){Pages->SetActiveWidgetIndex(Index);return FReply::Handled();})
          [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox")).Padding(FMargin(10,4))
            .BorderBackgroundColor_Lambda([Pages,Index](){return Pages->GetActiveWidgetIndex()==Index?FLinearColor(0.42f,0.30f,0.02f,0.45f):FLinearColor::Transparent;})
            [SNew(STextBlock).Text(FText::FromString(Label)).Font(OptFont(12))
              .ColorAndOpacity_Lambda([Pages,Index](){return FSlateColor(Pages->GetActiveWidgetIndex()==Index?FLinearColor::White:LoginOptionsGold);})]]];
        auto Rows=SNew(SVerticalBox);
        Pages->AddSlot()[WowScroll(SNew(SScrollBox).ScrollBarStyle(WowScrollStyle()).ScrollBarThickness(FVector2D(12.f, 12.f)).ConsumeMouseWheel(EConsumeMouseWheel::Always)+SScrollBox::Slot()[Rows])];
        Rows->AddSlot().AutoHeight().Padding(0,2,0,2)
        [SNew(STextBlock).Text(FText::FromString(Label)).Font(FWowNativeWidgetStyle::Heading(20)).ColorAndOpacity(LoginOptionsGold)];
        Rows->AddSlot().AutoHeight().Padding(0,0,0,12)
        [SNew(STextBlock).Text(FText::FromString(Subtext)).AutoWrapText(true).Font(OptFont(10)).ColorAndOpacity(LoginOptionsText)];
        return Rows;
    };
    auto AddOption=[this](TSharedRef<SVerticalBox> Rows,const TCHAR* Key,const FString& Label)
    {
        const FString Name(Key);
        Rows->AddSlot().AutoHeight().Padding(2,7)
        [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(OptionTip(Name))
          .IsChecked_Lambda([Name](){return FWowClientPreferences::GetWorldOption(Name)?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
          .OnCheckStateChanged_Lambda([this,Name](ECheckBoxState State)
          {const bool Enabled=State==ECheckBoxState::Checked; FWowClientPreferences::SetWorldOption(Name,Enabled); OnInterfaceOptionChanged.ExecuteIfBound(Name,Enabled);})
          [SNew(STextBlock).Text(FText::FromString(Label)).AutoWrapText(true).Font(OptFont(12)).ColorAndOpacity(LoginOptionsText)]];
    };
    auto Quests=AddPage(Loc(TEXT("Quests"), TEXT("任务"), TEXT("任務")), Loc(TEXT("Quest text speed and the objective tracker."), TEXT("任务文本显示速度与目标追踪设置。"), TEXT("任務文字顯示速度與目標追蹤設定。")));
    AddOption(Quests,TEXT("instantquesttext"), Loc(TEXT("Fast Quest Text"), TEXT("快速显示任务文本"), TEXT("快速顯示任務文字")));
    Quests->AddSlot().AutoHeight().Padding(2,8)
    [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Show quest and gossip text instantly. Turn off to reveal it gradually, word by word."), TEXT("立即显示任务和对话内容。关闭后逐字显示。"), TEXT("立即顯示任務與對話內容。關閉後逐字顯示。"))))
      .Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)];
    AddOption(Quests,TEXT("autoquestwatch"), Loc(TEXT("Automatic Quest Tracking"), TEXT("自动任务追踪"), TEXT("自動任務追蹤")));
    Quests->AddSlot().AutoHeight().Padding(2,8)
    [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Newly accepted quests are tracked automatically. Tracked quests are remembered per character between sessions."), TEXT("新接取的任务将自动加入追踪列表，并按角色保存。"), TEXT("新接取的任務將自動加入追蹤清單，並依角色儲存。"))))
      .Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)];
    AddOption(Quests,TEXT("showquestlevel"), Loc(TEXT("Show Quest Level"), TEXT("显示任务等级"), TEXT("顯示任務等級")));
    Quests->AddSlot().AutoHeight().Padding(2,8)
    [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Show each quest's level in front of its title, e.g. [12] The Fargodeep Mine, in the quest log and the objectives tracker."), TEXT("在任务日志与追踪器中的任务名称前显示等级。"), TEXT("在任務日誌與追蹤器中的任務名稱前顯示等級。"))))
      .Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)];
    AddOption(Quests,TEXT("autotrackzonequests"), Loc(TEXT("Track Quests in Current Zone"), TEXT("自动追踪当前区域任务"), TEXT("自動追蹤目前區域任務")));
    Quests->AddSlot().AutoHeight().Padding(2,8)
    [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Also track every quest that belongs to the zone you are in; they leave the tracker when you leave the zone."), TEXT("自动追踪当前所在区域的全部任务；离开该区域后自动移除。"), TEXT("自動追蹤目前所在區域的全部任務；離開該區域後自動移除。"))))
      .Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)];
    // r383 (Stefan 16.10: "wasn't the old one supposed to be the fallback?"): the native tracker.
    AddOption(Quests,TEXT("nativequesttracker"), Loc(TEXT("Classic Native Objective Tracker"), TEXT("经典原生任务追踪器"), TEXT("經典原生任務追蹤器")));
    Quests->AddSlot().AutoHeight().Padding(2,8)
    [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("The objectives tracker drawn by the client itself instead of the interface's WatchFrame. Use it if the tracker is missing or an addon replaces it badly."), TEXT("使用客户端原生绘制的任务追踪器，而非界面 WatchFrame。若追踪器异常可启用此项。"), TEXT("使用客戶端原生繪製的任務追蹤器，而非介面 WatchFrame。若追蹤器異常可啟用此項。"))))
      .Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)];
    auto Names=AddPage(Loc(TEXT("Names"), TEXT("名称"), TEXT("名稱")), Loc(TEXT("Which names are shown over characters in the world."), TEXT("设置在世界中角色头顶显示哪些名称。"), TEXT("設定在世界中角色頭頂顯示哪些名稱。")));
    Names->AddSlot().AutoHeight().Padding(0,0,0,8)
    [SNew(SButton).ButtonStyle(FWowWindowStyle::Button()).ContentPadding(FMargin(10.f, 5.f))
      .OnClicked_Lambda([](){FWowClientPreferences::SetNameplateMode((FWowClientPreferences::GetNameplateMode()+1)%3);return FReply::Handled();})
      [SNew(STextBlock).Font(OptFont(11)).ColorAndOpacity(LoginOptionsGold).Text_Lambda([](){
        const FString Modes[]={
            Loc(TEXT("Names only"), TEXT("仅名称"), TEXT("僅名稱")),
            Loc(TEXT("Names and nameplates"), TEXT("名称与姓名板"), TEXT("名稱與血條名條")),
            Loc(TEXT("Target only"), TEXT("仅当前目标"), TEXT("僅目前目標"))
        };
        return FText::FromString(FString::Printf(TEXT("%s: %s"), *Loc(TEXT("V filter"), TEXT("V 键切换模式"), TEXT("V 鍵切換模式")), *Modes[FWowClientPreferences::GetNameplateMode()]));
      })]];
    Names->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Press V to cycle all NPC and player labels. NPC titles and guild names appear below names; your target keeps its nameplate."), TEXT("按 V 键可循环切换所有 NPC 和玩家名称/姓名板显示模式。"), TEXT("按 V 鍵可循環切換所有 NPC 與玩家名稱／名條顯示模式。")))).Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)];
    AddOption(Names,TEXT("chatbubbles"), Loc(TEXT("Show Chat Bubbles"), TEXT("显示聊天气泡"), TEXT("顯示聊天氣泡")));
    AddOption(Names,TEXT("chatbubblesparty"), Loc(TEXT("Show Party Chat Bubbles"), TEXT("显示小队聊天气泡"), TEXT("顯示隊伍聊天氣泡")));
    auto Combat=AddPage(Loc(TEXT("Combat"), TEXT("战斗"), TEXT("戰鬥")), Loc(TEXT("Targeting and combat behaviour."), TEXT("目标选择与战斗相关设置。"), TEXT("目標選擇與戰鬥相關設定。")));
    AddOption(Combat,TEXT("floatingcombattextdamage"), Loc(TEXT("Show Floating Damage Numbers"), TEXT("显示浮动战斗伤害数字"), TEXT("顯示浮動戰鬥傷害數字")));
    AddOption(Combat,TEXT("combattextsum"), Loc(TEXT("Combine damage numbers per target (2 seconds)"), TEXT("合并同一目标伤害数字（2 秒）"), TEXT("合併同一目標傷害數字（2 秒）")));
    AddOption(Combat,TEXT("combattextsumheals"), Loc(TEXT("Combine heals and resource gains you receive"), TEXT("合并收到的治疗与资源回复数字"), TEXT("合併收到的治療與資源回復數字")));
    AddOption(Combat,TEXT("combattextresource"), Loc(TEXT("Show Resource Gains (Mana, Rage, Energy, Runic Power)"), TEXT("显示资源回复（法力/怒气/能量/符能）"), TEXT("顯示資源回復（法力/怒氣/能量/符能）")));
    AddOption(Combat,TEXT("autolootdefault"), LocG(TEXT("AUTO_LOOT_DEFAULT_TEXT"), TEXT("Auto Loot"), TEXT("自动拾取"), TEXT("自動拾取")));
    AddOption(Combat,TEXT("lootundermouse"), LocG(TEXT("LOOT_UNDER_MOUSE_TEXT"), TEXT("Open Loot Window at Mouse"), TEXT("在鼠标位置打开拾取窗口"), TEXT("在滑鼠位置開啟拾取視窗")));
    // Auto Loot Key (3.3.5 Interface > Controls dropdown): held while looting it reverses Auto Loot.
    static TArray<TSharedPtr<FString>> AutoLootKeyNames;
    AutoLootKeyNames = {
        MakeShared<FString>(TEXT("Shift")),
        MakeShared<FString>(TEXT("Ctrl")),
        MakeShared<FString>(TEXT("Alt")),
        MakeShared<FString>(Loc(TEXT("None"), TEXT("无"), TEXT("無")))
    };
    Combat->AddSlot().AutoHeight().Padding(2,6)
    [SNew(SBox).WidthOverride(360.f).HAlign(HAlign_Left)
      [MakeComboRow(LocG(TEXT("AUTO_LOOT_KEY_TEXT"), TEXT("Auto Loot Key"), TEXT("自动拾取按键"), TEXT("自動拾取按鍵")),&AutoLootKeyNames,
        [](TSharedPtr<FString> Item){const int32 Key=AutoLootKeyNames.IndexOfByPredicate([&Item](const TSharedPtr<FString>& N){return *N==*Item;});
          if(Key!=INDEX_NONE) FWowClientPreferences::SetAutoLootKey(Key);},
        TAttribute<FText>::CreateLambda([](){return FText::FromString(*AutoLootKeyNames[FWowClientPreferences::GetAutoLootKey()]);}))]];
    Combat->AddSlot().AutoHeight().Padding(2,4,2,8)
    [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){const int32 Key=FWowClientPreferences::GetAutoLootKey();
        return FText::FromString(Key==3
            ? Loc(TEXT("No key reverses Auto Loot."), TEXT("未设置反转自动拾取的快捷键。"), TEXT("未設定反轉自動拾取的快速鍵。"))
            : Loc(
                TEXT("Hold %s when looting to reverse Auto Loot: with Auto Loot on you get the loot window, with it off everything is taken."),
                TEXT("拾取时按住 %s 可临时反转自动拾取状态。"),
                TEXT("拾取時按住 %s 可暫時反轉自動拾取狀態。")).Replace(TEXT("%s"), **AutoLootKeyNames[Key]));})
      .AutoWrapText(true).ColorAndOpacity(LoginOptionsText)];
    // r224 (Stefan 11.10): 3.3.5 Interface Options > Display: Show Helm / Show Cloak. The boxes
    // mirror the server's player flags; a click sends the change (ShowHelm/ShowCloak).
    auto Display=AddPage(Loc(TEXT("Display"), TEXT("显示"), TEXT("顯示")), Loc(TEXT("How your character looks to everyone. Saved on the server for this character."), TEXT("控制其他玩家看到的角色外观（由服务器保存）。"), TEXT("控制其他玩家看到的角色外觀（由伺服器儲存）。")));
    AddOption(Display,TEXT("showhelm"), LocG(TEXT("SHOW_HELM"), TEXT("Show Helm"), TEXT("显示头盔"), TEXT("顯示頭盔")));
    AddOption(Display,TEXT("showcloak"), LocG(TEXT("SHOW_CLOAK"), TEXT("Show Cloak"), TEXT("显示披风"), TEXT("顯示披風")));
    auto Bars=AddPage(Loc(TEXT("Action Bars"), TEXT("动作条"), TEXT("快捷列")), Loc(TEXT("Extra action bars and how the bars behave."), TEXT("额外动作条与技能施放行为设置。"), TEXT("額外快捷列與技能施放行為設定。")));
    // The client's names, with the main-bar page each one shows (the page arrows skip pages that
    // are already on screen) - the numbers 3-6 did not match the pages (Stefan 10.10).
    AddOption(Bars,TEXT("actionbar3"), Loc(TEXT("Bottom Left Bar (page 6)"), TEXT("左下方动作条（第 6 页）"), TEXT("左下方快捷列（第 6 頁）")));
    AddOption(Bars,TEXT("actionbar4"), Loc(TEXT("Bottom Right Bar (page 5)"), TEXT("右下方动作条（第 5 页）"), TEXT("右下方快捷列（第 5 頁）")));
    AddOption(Bars,TEXT("actionbar5"), Loc(TEXT("Right Bar (page 3)"), TEXT("右侧动作条（第 3 页）"), TEXT("右側快捷列（第 3 頁）")));
    AddOption(Bars,TEXT("actionbar6"), Loc(TEXT("Right Bar 2 (page 4)"), TEXT("右侧动作条 2（第 4 页）"), TEXT("右側快捷列 2（第 4 頁）")));
    AddOption(Bars,TEXT("alwaysshowactionbars"), Loc(TEXT("Show empty action bar slots"), TEXT("始终显示动作条空栏位"), TEXT("始終顯示快捷列空欄位")));
    AddOption(Bars,TEXT("showcooldowntime"), Loc(TEXT("Show cooldown time"), TEXT("显示冷却时间数字"), TEXT("顯示冷卻時間數字")));
    AddOption(Bars,TEXT("holdtorecast"), Loc(TEXT("Hold an action key to cast it again"), TEXT("按住快捷键连续施放"), TEXT("按住快速鍵連續施放")));
    auto Units=AddPage(Loc(TEXT("Unit Frames"), TEXT("单位框体"), TEXT("單位框架")), Loc(TEXT("What the unit frames show, and the size of the interface and its parts."), TEXT("单位框体显示内容与各界面组件大小设置。"), TEXT("單位框架顯示內容與各介面組件大小設定。")));
    AddOption(Units,TEXT("showtargetoftarget"), LocG(TEXT("SHOW_TARGET_OF_TARGET_TEXT"), TEXT("Show target of target and focus target"), TEXT("显示目标的目标与焦点目标"), TEXT("顯示目標的目標與焦點目標")));
    AddOption(Units,TEXT("playerstatustext"), Loc(TEXT("Show health and resource values"), TEXT("显示生命值与资源数值"), TEXT("顯示生命值與資源數值")));
    AddOption(Units,TEXT("statustextpercentage"), Loc(TEXT("Show health and resources as percentages"), TEXT("以百分比显示生命值与资源"), TEXT("以百分比顯示生命值與資源")));
    Units->AddSlot().AutoHeight().Padding(0,18,0,8)
    [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(FString::Printf(TEXT("%s: %.0f%%"),
        FWowClientPreferences::IsVrUiMode()
            ? *Loc(TEXT("UI Scale (VR headset)"), TEXT("界面缩放（VR 头显）"), TEXT("介面縮放（VR 頭戴裝置）"))
            : *LocG(TEXT("UI_SCALE"), TEXT("UI Scale"), TEXT("界面缩放"), TEXT("介面縮放")),
        FWowClientPreferences::GetUIScale()*100.f));}).ColorAndOpacity(LoginOptionsGold)];
    Units->AddSlot().AutoHeight()
    [SNew(SWowStepSlider).LowText(TEXT("64%")).HighText(TEXT("150%")).ToolTip(WowTip(Loc(TEXT("Size of the whole game interface. The monitor and the VR headset each have their own value. 64-150 %: 64-100 % like the original client, above 100 % larger than it (the default bars may then not fit on smaller screens). The interface reloads a moment after you let go."), TEXT("整个游戏界面的缩放比例。松开后界面将自动重载。"), TEXT("整個遊戲介面的縮放比例。放開後介面將自動重載。")))).Value_Lambda([](){return (FWowClientPreferences::GetUIScale()-0.64f)/0.86f;})
      .OnValueChanged_Lambda([](float Value){FWowClientPreferences::SetUIScale(FMath::RoundToFloat((0.64f+Value*0.86f)*100.f)/100.f);})];
    // Per-group sizes on top of UI Scale; the frame manager applies them live (no reload).
    auto AddGroupScale=[&Units](const FString& Label,const FString& Tip,TFunction<float()> Get,TFunction<void(float)> Set)
    {
        Units->AddSlot().AutoHeight().Padding(0,14,0,6)
        [SNew(STextBlock).Font(OptFont()).Text_Lambda([Label,Get](){return FText::FromString(FString::Printf(TEXT("%s: %.0f%%"),*Label,Get()*100.f));}).ColorAndOpacity(LoginOptionsGold)];
        Units->AddSlot().AutoHeight()
        [SNew(SWowStepSlider).LowText(TEXT("50%")).HighText(TEXT("200%")).ToolTip(WowTip(Tip)).Value_Lambda([Get](){return (Get()-0.5f)/1.5f;})
          .OnValueChanged_Lambda([Set](float Value){Set(FMath::RoundToFloat((0.5f+Value*1.5f)*20.f)/20.f);})];
    };
    AddGroupScale(Loc(TEXT("Unit Frame Size"), TEXT("单位框体大小"), TEXT("單位框架大小")), Loc(TEXT("Size of the player, target, focus and party frames on top of UI Scale, 50 to 200 %."), TEXT("玩家、目标、焦点与小队框体大小（50%-200%）。"), TEXT("玩家、目標、焦點與隊伍框架大小（50%-200%）。")),
        [](){return FWowClientPreferences::GetUnitFrameScale();},[](float V){FWowClientPreferences::SetUnitFrameScale(V);});
    AddGroupScale(Loc(TEXT("Action Bar Size"), TEXT("动作条大小"), TEXT("快捷列大小")), Loc(TEXT("Size of the action bars on top of UI Scale, 50 to 200 %. The bars shrink automatically if they would not fit the screen width."), TEXT("动作条大小（50%-200%），超出屏幕宽度时会自动缩小。"), TEXT("快捷列大小（50%-200%），超出螢幕寬度時會自動縮小。")),
        [](){return FWowClientPreferences::GetActionBarScale();},[](float V){FWowClientPreferences::SetActionBarScale(V);});
    AddGroupScale(Loc(TEXT("Minimap Size"), TEXT("小地图大小"), TEXT("小地圖大小")), Loc(TEXT("Size of the minimap on top of UI Scale, 50 to 200 %."), TEXT("小地图缩放大小（50%-200%）。"), TEXT("小地圖縮放大小（50%-200%）。")),
        [](){return FWowClientPreferences::GetMinimapScale();},[](float V){FWowClientPreferences::SetMinimapScale(V);});
    auto Tips=AddPage(Loc(TEXT("Tooltips"), TEXT("鼠标提示"), TEXT("滑鼠提示")), Loc(TEXT("Where tooltips appear and how big they are."), TEXT("设置鼠标提示显示位置、大小与淡出时间。"), TEXT("設定滑鼠提示顯示位置、大小與淡出時間。")));
    AddOption(Tips,TEXT("tooltipatcursor"), Loc(TEXT("Tooltip follows mouse pointer"), TEXT("鼠标提示跟随指针"), TEXT("滑鼠提示跟隨游標")));
    Tips->AddSlot().AutoHeight().Padding(2,8)
    [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Off: tooltips appear above the bags in the bottom right corner, like the original client."), TEXT("关闭时提示框显示在右下角背包上方，与原版客户端一致。"), TEXT("關閉時提示框顯示在右下角背包上方，與原版客戶端一致。"))))
      .Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)];
    Tips->AddSlot().AutoHeight().Padding(0,18,0,8)
    [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(FString::Printf(TEXT("%s: %.0f%%"), *Loc(TEXT("Tooltip Scale"), TEXT("鼠标提示缩放"), TEXT("滑鼠提示縮放")), FWowClientPreferences::GetTooltipScale()*100.f));}).ColorAndOpacity(LoginOptionsGold)];
    Tips->AddSlot().AutoHeight()
    [SNew(SWowStepSlider).LowText(TEXT("50%")).HighText(TEXT("150%")).ToolTip(WowTip(Loc(TEXT("Size of tooltips, 50 to 150 %."), TEXT("鼠标提示缩放比例（50%-150%）。"), TEXT("滑鼠提示縮放比例（50%-150%）。")))).Value_Lambda([](){return FWowClientPreferences::GetTooltipScale()-0.5f;})
      .OnValueChanged_Lambda([](float Value){FWowClientPreferences::SetTooltipScale(FMath::RoundToFloat((0.5f+Value)*20.f)/20.f);})];
    // Stefan 11.10: how long a unit's tooltip stays after the pointer leaves it (moving mobs).
    Tips->AddSlot().AutoHeight().Padding(0,18,0,8)
    [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){const float T=FWowClientPreferences::GetTooltipFadeTime();
        return FText::FromString(T<=0.f
            ? Loc(TEXT("Tooltip Fade Time: off"), TEXT("提示淡出时间：关闭"), TEXT("提示淡出時間：關閉"))
            : FString::Printf(TEXT("%s: %.1f s"), *Loc(TEXT("Tooltip Fade Time"), TEXT("提示淡出时间"), TEXT("提示淡出時間")), T));}).ColorAndOpacity(LoginOptionsGold)];
    Tips->AddSlot().AutoHeight()
    [SNew(SWowStepSlider).LowText(TEXT("0 s")).HighText(TEXT("5 s"))
      .ToolTip(WowTip(Loc(TEXT("How long a creature's or player's tooltip stays after the pointer leaves it, before it fades out. 0 hides it at once."), TEXT("鼠标移开单位后提示框停留的时间；设为 0 立即隐藏。"), TEXT("滑鼠移開單位後提示框停留的時間；設為 0 立即隱藏。"))))
      .Value_Lambda([](){return FWowClientPreferences::GetTooltipFadeTime()/5.f;})
      .OnValueChanged_Lambda([](float Value){FWowClientPreferences::SetTooltipFadeTime(FMath::RoundToFloat(Value*5.f*10.f)/10.f);})];
    auto Camera=AddPage(Loc(TEXT("Camera"), TEXT("镜头"), TEXT("鏡頭")), Loc(TEXT("Camera speed and the effects drawn on the camera."), TEXT("镜头旋转灵敏度与镜头特效设置。"), TEXT("鏡頭旋轉靈敏度與鏡頭特效設定。")));
    auto Mouse=AddPage(Loc(TEXT("Mouse"), TEXT("鼠标"), TEXT("滑鼠")), Loc(TEXT("The mouse pointer."), TEXT("鼠标指针大小与外观设置。"), TEXT("滑鼠游標大小與外觀設定。")));
    Camera->AddSlot().AutoHeight().Padding(0,12,0,6)
    [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(FString::Printf(TEXT("%s: %.0f%%"), *Loc(TEXT("Camera sensitivity"), TEXT("镜头灵敏度"), TEXT("鏡頭靈敏度")), FWowClientPreferences::GetCameraMouseSensitivity()*100.f));}).ColorAndOpacity(LoginOptionsGold)];
    Camera->AddSlot().AutoHeight()
    [SNew(SWowStepSlider).ToolTip(WowTip(Loc(TEXT("How fast the camera turns when you drag with the mouse."), TEXT("拖动鼠标旋转镜头时的转动速度。"), TEXT("拖曳滑鼠旋轉鏡頭時的轉動速度。")))).Value_Lambda([](){return (FWowClientPreferences::GetCameraMouseSensitivity()-.25f)/2.75f;})
      .OnValueChanged_Lambda([](float Value){FWowClientPreferences::SetCameraMouseSensitivity(FMath::RoundToFloat((.25f+Value*2.75f)*100.f)/100.f);})];
    Mouse->AddSlot().AutoHeight().Padding(0,12,0,6)
    [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(FString::Printf(TEXT("%s: %.0f%%"), *Loc(TEXT("Cursor size"), TEXT("指针大小"), TEXT("游標大小")), FWowClientPreferences::GetMouseCursorScale()*100.f));}).ColorAndOpacity(LoginOptionsGold)];
    Mouse->AddSlot().AutoHeight()
    [SNew(SWowStepSlider).LowText(TEXT("50%")).HighText(TEXT("200%")).ToolTip(WowTip(Loc(TEXT("Size of the mouse pointer. In VR it is drawn 5 times bigger on top of this."), TEXT("鼠标指针缩放大小（50%-200%）。"), TEXT("滑鼠游標縮放大小（50%-200%）。")))).Value_Lambda([](){return (FWowClientPreferences::GetMouseCursorScale()-.5f)/1.5f;})
      .OnValueChanged_Lambda([](float Value){FWowClientPreferences::SetMouseCursorScale(FMath::RoundToFloat((.5f+Value*1.5f)*100.f)/100.f);})];
    Mouse->AddSlot().AutoHeight().Padding(0,12)
    [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Cursor size applies to the metal glove in both cursor modes."), TEXT("指针大小对硬件和软件指针模式下的铁手套均生效。"), TEXT("游標大小對硬體與軟體游標模式下的鐵手套皆生效。")))).Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)];
    // r351 (Stefan 15.10): cursor sets - every folder in <client>\User\Cursor is a set.
    {
        static TArray<TSharedPtr<FString>> GCursorSetOptions;
        static FString DefaultSetLabel;
        DefaultSetLabel = Loc(TEXT("Default (WoW)"), TEXT("默认（魔兽世界）"), TEXT("預設（魔獸世界）"));
        GCursorSetOptions.Reset();
        GCursorSetOptions.Add(MakeShared<FString>(DefaultSetLabel));
        for (const FString& SetName : UWowCursorManager::ListCursorSets()) GCursorSetOptions.Add(MakeShared<FString>(SetName));
        Mouse->AddSlot().AutoHeight().Padding(0,18,0,6)
        [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Experimental"), TEXT("实验功能"), TEXT("實驗功能")))).Font(OptFont()).ColorAndOpacity(LoginOptionsGold)];
        Mouse->AddSlot().AutoHeight().Padding(0,4)
        [MakeComboRow(Loc(TEXT("Cursor set"), TEXT("自定义指针包"), TEXT("自訂游標包")), &GCursorSetOptions,
            [](TSharedPtr<FString> Item) { UWowCursorManager::SetActiveCursorSet(*Item == DefaultSetLabel ? FString() : *Item); },
            TAttribute<FText>::CreateLambda([]()
            {
                const FString Active = UWowCursorManager::GetActiveCursorSet();
                return FText::FromString(Active.IsEmpty() ? DefaultSetLabel : Active);
            }))];
        Mouse->AddSlot().AutoHeight().Padding(0,8)
        [SNew(STextBlock).Text(FText::FromString(Loc(
                TEXT("Experimental. Every folder in %s is a cursor set: .png, .tga, .bmp, .jpg, .blp, .cur, .ico or animated .ani files up to 256 x 256. Reopen the options to see new folders."),
                TEXT("实验功能。%s 中的每个文件夹都会被识别为一套自定义指针包（支持 .png/.tga/.cur/.ani 等格式）。添加后重新打开选项即可生效。"),
                TEXT("實驗功能。%s 中的每個資料夾都會被識別為一套自訂游標包（支援 .png/.tga/.cur/.ani 等格式）。新增後重新開啟選項即可生效。"))
            .Replace(TEXT("%s"), *FPaths::ConvertRelativePathToFull(UWowCursorManager::GetCursorSetsFolder()))))
            .Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)];
    }
    AddOption(Camera,TEXT("weatherlens"), Loc(TEXT("Rain and melting snow on the camera"), TEXT("镜头雨滴与融雪效果"), TEXT("鏡頭雨滴與融雪效果")));
    AddOption(Camera,TEXT("wetlens"), Loc(TEXT("Camera drips after leaving water"), TEXT("离开水面后镜头水滴"), TEXT("離開水面後鏡頭水滴")));
    AddOption(Camera,TEXT("frostlens"), Loc(TEXT("Corner frost and blue tint in cold weather"), TEXT("寒冷天气边缘结霜与冷色调"), TEXT("寒冷天氣邊緣結霜與冷色調")));
    AddOption(Camera,TEXT("satelliterecord"), Loc(TEXT("Record Satellite v2 map tiles while playing"), TEXT("游玩时录制卫星 v2 世界地图图块"), TEXT("遊玩時錄製衛星 v2 世界地圖圖塊")));
    AddOption(Camera,TEXT("headlook"), Loc(TEXT("Character looks at target / camera direction"), TEXT("角色头部转向目标 / 镜头方向"), TEXT("角色頭部轉向目標 / 鏡頭方向")));
    // Stefan 11.10: the grey inset panels made this page look unlike the other tabs; the list and
    // the page sit on the window's own background like everywhere else.
    auto InsetPanel=[](TSharedRef<SWidget> Content,float PanelPadding)->TSharedRef<SWidget>
    {
        return SNew(SBox).Padding(PanelPadding)[Content];
    };
    return SNew(SVerticalBox)
      +SVerticalBox::Slot().FillHeight(1)
      [SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth().Padding(0,0,10,0)
        [SNew(SBox).WidthOverride(150.f)[InsetPanel(SNew(SScrollBox).ScrollBarStyle(WowScrollStyle())+SScrollBox::Slot()[Categories],4.f)]]
        +SHorizontalBox::Slot().FillWidth(1)
        [InsetPanel(Pages,12.f)]]
      +SVerticalBox::Slot().AutoHeight().Padding(0,8)
      [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Hold Ctrl and drag with the left mouse button to move a frame."), TEXT("按住 Ctrl 并用鼠标左键拖动可移动界面框体。"), TEXT("按住 Ctrl 並以滑鼠左鍵拖曳可移動介面框架。")))).Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)]
      +SVerticalBox::Slot().AutoHeight()
      [MakeOptionButton(Loc(TEXT("Reset frames"), TEXT("重置框体位置"), TEXT("重設框架位置")),FOnClicked::CreateLambda([](){FWowFrameLayout::Reset();return FReply::Handled();}))];
}

static TSharedRef<SWidget> MakeWeatherMixRow()
{
    struct FMixBox { FString Label; int32 Bit; };
    const FMixBox Boxes[] = {
        { Loc(TEXT("Overcast"), TEXT("阴天"), TEXT("陰天")), 1 },
        { Loc(TEXT("Fog"), TEXT("大雾"), TEXT("濃霧")), 2 },
        { Loc(TEXT("Rain"), TEXT("下雨"), TEXT("下雨")), 4 },
        { Loc(TEXT("Thunderstorm"), TEXT("雷暴"), TEXT("雷雨")), 8 },
        { Loc(TEXT("Snow"), TEXT("下雪"), TEXT("下雪")), 16 },
        { Loc(TEXT("Sandstorm"), TEXT("沙尘暴"), TEXT("沙塵暴")), 32 },
        { Loc(TEXT("Ash"), TEXT("火山灰"), TEXT("火山灰")), 64 }
    };
    constexpr int32 Precipitation = 4|8|16|32|64;
    auto GetMix = [](){ const auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.WeatherPreviewMix")); return C?C->GetInt():0; };
    TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(14.f,4.f));
    for (const FMixBox& Box : Boxes)
    {
        const int32 Bit = Box.Bit;
        Row->AddSlot()
        [SNew(SWowCheckButton).Style(WowCheckStyle())
            .ToolTip(WowTip(Loc(TEXT("Test: combine weathers. Fog and overcast mix with anything; only one kind of rain, snow, sand or ash at a time. Uses the strength slider below."), TEXT("测试：组合多种天气。雾与阴天可任意叠加；雨、雪、沙尘、火山灰同时仅能选一种。"), TEXT("測試：組合多種天氣。霧與陰天可任意疊加；雨、雪、沙塵、火山灰同時僅能選一種。"))))
            .IsChecked_Lambda([GetMix,Bit](){ return (GetMix()&Bit)?ECheckBoxState::Checked:ECheckBoxState::Unchecked; })
            .IsEnabled_Lambda([GetMix,Bit](){ const int32 Mix=GetMix(); return !(Bit&Precipitation) || (Mix&Bit) || !(Mix&Precipitation); })
            .OnCheckStateChanged_Lambda([GetMix,Bit](ECheckBoxState S){
                int32 Mix=GetMix();
                Mix = S==ECheckBoxState::Checked ? (Mix|Bit) : (Mix&~Bit);
                if(auto* M=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.WeatherPreviewMix"))) M->Set(Mix,ECVF_SetByCode);
                if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.WeatherPreview"))) C->Set(Mix?10:0,ECVF_SetByCode); })
            [SNew(STextBlock).Text(FText::FromString(Box.Label)).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]];
    }
    return Row;
}

TSharedRef<SWidget> SWowLoginOptions::BuildTestPage()
{
    return WowScroll(SNew(SScrollBox).ScrollBarStyle(WowScrollStyle()).ScrollBarThickness(FVector2D(12.f, 12.f)).ConsumeMouseWheel(EConsumeMouseWheel::Always) + SScrollBox::Slot()
    [SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,10)
        [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Temporary world previews. Your saved settings and the server clock are unchanged."), TEXT("临时世界预览，不会修改你已保存的设置或服务器时间。"), TEXT("暫時世界預覽，不會修改你已儲存的設定或伺服器時間。")))).Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(0,12,0,3)
            [MakeComboRow(Loc(TEXT("Weather preview"), TEXT("天气预览"), TEXT("天氣預覽")),&WeatherPreviewOptions,
                [this](TSharedPtr<FString> Item) { const int32 Index=FMath::Max(0,WeatherPreviewOptions.IndexOfByKey(Item));
                    if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.WeatherPreview"))) C->Set(Index,ECVF_SetByCode);
                    if(Index!=10) if(auto* M=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.WeatherPreviewMix"))) M->Set(0,ECVF_SetByCode); },
                TAttribute<FText>::CreateLambda([this]() { const auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.WeatherPreview")); return FText::FromString(*WeatherPreviewOptions[FMath::Clamp(C?C->GetInt():0,0,WeatherPreviewOptions.Num()-1)]); }))]
            // r534 (Stefan: "mixing weather, we could make it checkboxes, and if some weather don't mix,
            // disable the other checkbox"): fog and overcast mix with anything; one kind of precipitation.
            + SVerticalBox::Slot().AutoHeight().Padding(0,6,0,2)
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Mix weather:"), TEXT("混合天气："), TEXT("混合天氣：")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(0,2)
            [MakeWeatherMixRow()]
            + SVerticalBox::Slot().AutoHeight().Padding(0,2)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){ const auto* P=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.WeatherPreview")); if(!P||P->GetInt()<3) return FText::FromString(Loc(TEXT("Weather strength: not applicable"), TEXT("天气强度：不适用"), TEXT("天氣強度：不適用"))); const auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.WeatherPreviewStrength")); return FText::FromString(FString::Printf(TEXT("%s: %.0f%%"), *Loc(TEXT("Weather strength"), TEXT("天气强度"), TEXT("天氣強度")), (C?C->GetFloat():0.7f)*100)); }).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(0,2)
            [SNew(SWowStepSlider).ToolTip(WowTip(Loc(TEXT("Test: how strong the previewed rain, snow or fog is. 100-200 % boosts the effects."), TEXT("测试：调整预览雨、雪或雾的强度。100%-200% 将增强视觉效果。"), TEXT("測試：調整預覽雨、雪或霧的強度。100%-200% 將增強視覺效果。"))))
                .Value_Lambda([](){ const auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.WeatherPreviewStrength")); return (C?C->GetFloat():0.7f)/2.f; })
                .OnValueChanged_Lambda([](float V){ if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.WeatherPreviewStrength"))) C->Set(V*2.f,ECVF_SetByCode); })
                .IsEnabled_Lambda([](){ const auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.WeatherPreview")); return C&&C->GetInt()>=3; })]
            + SVerticalBox::Slot().AutoHeight().Padding(0,6,0,2)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){ const auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.SeaState")); const float V=C?C->GetFloat():-1.f;
                return FText::FromString(V<0.f
                    ? Loc(TEXT("Sea state: follows the weather"), TEXT("海面波浪：跟随天气"), TEXT("海面波浪：跟隨天氣"))
                    : Loc(TEXT("Sea state (test): %p% (0 calm, 100 storm)"), TEXT("海面波浪（测试）：%p%（0 平静，100 风暴）"), TEXT("海面波浪（測試）：%p%（0 平靜，100 風暴）")).Replace(TEXT("%p"), *FString::Printf(TEXT("%.0f"), V*100.f))); }).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(0,2)
            [SNew(SWowStepSlider).ToolTip(WowTip(Loc(TEXT("Test: waves from calm (0) to storm (100). Press the button below to let the weather decide again."), TEXT("测试：从平静（0）到风暴（100）的海浪强度。点击下方按钮恢复跟随天气。"), TEXT("測試：從平靜（0）到風暴（100）的海浪強度。點擊下方按鈕恢復跟隨天氣。"))))
                .Value_Lambda([](){ const auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.SeaState")); return FMath::Max(0.f,C?C->GetFloat():0.f); })
                .OnValueChanged_Lambda([](float V){ if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.SeaState"))) C->Set(V,ECVF_SetByCode); })]
            + SVerticalBox::Slot().AutoHeight().Padding(0,2)
            [MakeOptionButton(Loc(TEXT("Sea follows the weather"), TEXT("海面波浪跟随天气"), TEXT("海面波浪跟隨天氣")),FOnClicked::CreateLambda([](){
                if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.SeaState"))) C->Set(-1.f,ECVF_SetByCode); return FReply::Handled();}))]
            + SVerticalBox::Slot().AutoHeight().Padding(0,2,0,12)
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Clear has 16% cloud cover; Overcast has 100%. Strength applies to precipitation and fog, not cloud cover. 100-200% boosts visual effects. Automatic restores your weather source and ambient haze."), TEXT("晴朗约 16% 云量，阴天为 100%。强度作用于降水与雾效。选择自动可恢复默认天气源。"), TEXT("晴朗約 16% 雲量，陰天為 100%。強度作用於降水與霧效。選擇自動可恢復預設天氣來源。")))).Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)]


        + SVerticalBox::Slot().AutoHeight().Padding(0,10)
        [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Loc(TEXT("Test page: the sky follows the normal game clock. Untick to choose a time below."), TEXT("天空时间跟随正常游戏时钟。取消勾选即可在下方手动选择时间。"), TEXT("天空時間跟隨正常遊戲時鐘。取消勾選即可在下方手動選擇時間。")))).IsChecked_Lambda([](){return WowTestControls::ClockMinutes()<0?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
            .OnCheckStateChanged_Lambda([](ECheckBoxState S){if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.TestTime"))) C->Set(S==ECheckBoxState::Checked?-1.f:720.f,ECVF_SetByCode);})
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Automatic time"), TEXT("自动时间"), TEXT("自動時間")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
        + SVerticalBox::Slot().AutoHeight()
        [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){const int32 M=FMath::RoundToInt(FMath::Max(0.f,WowTestControls::ClockMinutes()));return FText::FromString(WowTestControls::ClockMinutes()<0
            ? Loc(TEXT("Clock follows normal time"), TEXT("时钟跟随正常时间"), TEXT("時鐘跟隨正常時間"))
            : FString::Printf(TEXT("%s: %02d:%02d"), *Loc(TEXT("Test clock"), TEXT("测试时钟"), TEXT("測試時鐘")), M/60, M%60));}).ColorAndOpacity(LoginOptionsText)]
        + SVerticalBox::Slot().AutoHeight().Padding(0,5)
        [SNew(SWowStepSlider).ToolTip(WowTip(Loc(TEXT("Test: time of day for the sky and light. Untick Automatic time first."), TEXT("测试：调整天空与光照的时间点。请先取消勾选自动时间。"), TEXT("測試：調整天空與光照的時間點。請先取消勾選自動時間。")))).Value_Lambda([](){return FMath::Max(0.f,WowTestControls::ClockMinutes())/1439.f;})
            .OnValueChanged_Lambda([](float V){if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.TestTime"))) C->Set(FMath::RoundToFloat(V*1439.f),ECVF_SetByCode);})]
        + SVerticalBox::Slot().AutoHeight().Padding(0,5)
        [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth()[MakeOptionButton(TEXT("06:00"),FOnClicked::CreateLambda([](){if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.TestTime"))) C->Set(360.f,ECVF_SetByCode);return FReply::Handled();}))]
            + SHorizontalBox::Slot().AutoWidth().Padding(4,0)[MakeOptionButton(TEXT("12:00"),FOnClicked::CreateLambda([](){if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.TestTime"))) C->Set(720.f,ECVF_SetByCode);return FReply::Handled();}))]
            + SHorizontalBox::Slot().AutoWidth().Padding(4,0)[MakeOptionButton(TEXT("18:00"),FOnClicked::CreateLambda([](){if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.TestTime"))) C->Set(1080.f,ECVF_SetByCode);return FReply::Handled();}))]
            + SHorizontalBox::Slot().AutoWidth()[MakeOptionButton(TEXT("00:00"),FOnClicked::CreateLambda([](){if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.TestTime"))) C->Set(0.f,ECVF_SetByCode);return FReply::Handled();}))]]
        + SVerticalBox::Slot().AutoHeight().Padding(0,12)
        [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(OptionTip(TEXT("weatherlens"))).IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("weatherlens"))?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
            .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("weatherlens"),S==ECheckBoxState::Checked);})
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Rain and melting snow on camera lens"), TEXT("镜头雨滴与融雪效果"), TEXT("鏡頭雨滴與融雪效果")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
        + SVerticalBox::Slot().AutoHeight().Padding(0,4)
        [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(OptionTip(TEXT("wetlens"))).IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("wetlens"))?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
            .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("wetlens"),S==ECheckBoxState::Checked);})
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Camera drips after leaving water"), TEXT("离开水面后镜头水滴"), TEXT("離開水面後鏡頭水滴")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
        + SVerticalBox::Slot().AutoHeight().Padding(0,4)
        [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(OptionTip(TEXT("frostlens"))).IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("frostlens"))?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
            .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("frostlens"),S==ECheckBoxState::Checked);})
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Corner frost and blue tint in cold weather"), TEXT("寒冷天气边缘结霜与冷色调"), TEXT("寒冷天氣邊緣結霜與冷色調")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
        + SVerticalBox::Slot().AutoHeight().Padding(0,3)
        [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Frost builds gradually outdoors, faster in snowstorms. It thaws in shelter or warmer weather. Cosmetic only."), TEXT("在户外会逐渐结霜，暴风雪中更快；进入室内或温暖地区会融化。仅作视觉效果。"), TEXT("在戶外會逐漸結霜，暴風雪中更快；進入室內或溫暖地區會融化。僅作視覺效果。")))).Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)]
        // Rendering experiments (Claude-Perf): set here, not typed as console commands.
        + SVerticalBox::Slot().AutoHeight().Padding(0,4)
        [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Loc(TEXT("Feet are placed on slopes and steps instead of floating or sinking in."), TEXT("角色双脚自动贴合斜坡与台阶，不再悬空或穿模。"), TEXT("角色雙腳自動貼合斜坡與台階，不再懸空或穿模。")))).IsChecked_Lambda([](){ const auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.FootIK")); return (!C||C->GetInt()!=0)?ECheckBoxState::Checked:ECheckBoxState::Unchecked; })
            .OnCheckStateChanged_Lambda([](ECheckBoxState S){ if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.FootIK"))) C->Set(S==ECheckBoxState::Checked?1:0,ECVF_SetByCode); })
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Feet follow the ground (foot IK for players and humanoids)"), TEXT("双脚贴合地面（玩家与人形生物足部 IK）"), TEXT("雙腳貼合地面（玩家與人形生物足部 IK）")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
        + SVerticalBox::Slot().AutoHeight().Padding(0,4)
        [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Loc(TEXT("Mounts and animals tilt with the ground when they walk up or down hills."), TEXT("坐骑与四足生物在上下坡时随地形倾斜。"), TEXT("坐騎與四足生物在上下坡時隨地形傾斜。")))).IsChecked_Lambda([](){ const auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.GroundTilt")); return (!C||C->GetInt()!=0)?ECheckBoxState::Checked:ECheckBoxState::Unchecked; })
            .OnCheckStateChanged_Lambda([](ECheckBoxState S){ if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.GroundTilt"))) C->Set(S==ECheckBoxState::Checked?1:0,ECVF_SetByCode); })
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Mounts and four-legged creatures lean with slopes"), TEXT("坐骑与四足生物随坡度倾斜"), TEXT("坐騎與四足生物隨坡度傾斜")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
        + SVerticalBox::Slot().AutoHeight().Padding(0,10)
        [MakeOptionButton(Loc(TEXT("Restore automatic weather and time"), TEXT("恢复自动天气与时间"), TEXT("恢復自動天氣與時間")),FOnClicked::CreateLambda([](){
            if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.TestTime"))) C->Set(-1.f,ECVF_SetByCode);
            if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.WeatherPreview"))) C->Set(0,ECVF_SetByCode);
            if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.WeatherPreviewMix"))) C->Set(0,ECVF_SetByCode);
            if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.SeaState"))) C->Set(-1.f,ECVF_SetByCode);
            return FReply::Handled();}))]
    ]);
}

TSharedRef<SWidget> SWowLoginOptions::BuildExperimentalPage()
{
    static int32 GExperimentalTab = 0;
    auto ExpPages=SNew(SWidgetSwitcher);
    auto ExpCategories=SNew(SVerticalBox);
    auto AddExpTab=[&](const FString& Label,const FString& Blurb,TSharedRef<SVerticalBox> Rows)
    {
        const int32 Index=ExpPages->GetNumWidgets();
        ExpCategories->AddSlot().AutoHeight()
        [SNew(SButton).ButtonStyle(FCoreStyle::Get(),"NoBorder").ContentPadding(0).Cursor(EMouseCursor::Hand)
          .OnClicked_Lambda([ExpPages,Index](){GExperimentalTab=Index;ExpPages->SetActiveWidgetIndex(Index);return FReply::Handled();})
          [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox")).Padding(FMargin(10,4))
            .BorderBackgroundColor_Lambda([ExpPages,Index](){return ExpPages->GetActiveWidgetIndex()==Index?FLinearColor(0.42f,0.30f,0.02f,0.45f):FLinearColor::Transparent;})
            [SNew(STextBlock).Text(FText::FromString(Label)).Font(OptFont(12))
              .ColorAndOpacity_Lambda([ExpPages,Index](){return FSlateColor(ExpPages->GetActiveWidgetIndex()==Index?FLinearColor::White:LoginOptionsGold);})]]];
        Rows->InsertSlot(0).AutoHeight().Padding(0,0,0,12)
        [SNew(STextBlock).Text(FText::FromString(Blurb)).AutoWrapText(true).Font(OptFont(10)).ColorAndOpacity(LoginOptionsText)];
        Rows->InsertSlot(0).AutoHeight().Padding(0,2,0,2)
        [SNew(STextBlock).Text(FText::FromString(Label)).Font(FWowNativeWidgetStyle::Heading(20)).ColorAndOpacity(LoginOptionsGold)];
        ExpPages->AddSlot()[WowScroll(SNew(SScrollBox).ScrollBarStyle(WowScrollStyle()).ScrollBarThickness(FVector2D(12.f, 12.f)).ConsumeMouseWheel(EConsumeMouseWheel::Always)+SScrollBox::Slot()[Rows])];
    };
    auto ExpCheck=[this](const TCHAR* Key,const FString& Label,const FString& Tip,bool bInverse)->TSharedRef<SWidget>
    {
        const FString Name(Key);
        return SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Tip))
            .IsChecked_Lambda([Name,bInverse](){return FWowClientPreferences::GetWorldOption(Name)!=bInverse?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
            .OnCheckStateChanged_Lambda([this,Name,bInverse](ECheckBoxState S){const bool bOn=(S==ECheckBoxState::Checked)!=bInverse; FWowClientPreferences::SetWorldOption(Name,bOn); OnInterfaceOptionChanged.ExecuteIfBound(Name,bOn);})
            [SNew(STextBlock).Text(FText::FromString(Label)).Font(OptFont()).ColorAndOpacity(LoginOptionsText)];
    };
    auto StealthLook=[this](const TCHAR* Key,const FString& Label,const FString& Tip)->TSharedRef<SWidget>
    {
        const FString Name(Key?Key:TEXT(""));
        return SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Tip))
            .IsChecked_Lambda([Name]()
            {
                const bool bAny=FWowClientPreferences::GetWorldOption(TEXT("stealthclassic"))
                    || FWowClientPreferences::GetWorldOption(TEXT("stealthpredator"))
                    || FWowClientPreferences::GetWorldOption(TEXT("stealthshadowonly"));
                const bool bOn=Name.IsEmpty()?!bAny:FWowClientPreferences::GetWorldOption(Name);
                return bOn?ECheckBoxState::Checked:ECheckBoxState::Unchecked;
            })
            .OnCheckStateChanged_Lambda([this,Name](ECheckBoxState)
            {
                for(const TCHAR* Look:{TEXT("stealthclassic"),TEXT("stealthpredator"),TEXT("stealthshadowonly")})
                {
                    const bool bOn=Name.Equals(Look);
                    FWowClientPreferences::SetWorldOption(Look,bOn);
                    OnInterfaceOptionChanged.ExecuteIfBound(Look,bOn);
                }
            })
            [SNew(STextBlock).Text(FText::FromString(Label)).Font(OptFont()).ColorAndOpacity(LoginOptionsText)];
    };
    auto CameraStyleNow=[]()->int32
    {
        if(!FWowClientPreferences::GetWorldOption(TEXT("isometriccamera"))) return 0;
        return FWowClientPreferences::GetWorldOption(TEXT("isodontstarve"))?2:1;
    };
    auto CameraStyle=[this,CameraStyleNow](int32 Style,const FString& Label,const FString& Tip)->TSharedRef<SWidget>
    {
        return SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Tip))
            .IsChecked_Lambda([Style,CameraStyleNow](){return !FWowVRSupport::IsActive() && CameraStyleNow()==Style?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
            .OnCheckStateChanged_Lambda([this,Style](ECheckBoxState)
            {
                const bool bIso=Style!=0, bDontStarve=Style==2;
                FWowClientPreferences::SetWorldOption(TEXT("isometriccamera"),bIso);
                OnInterfaceOptionChanged.ExecuteIfBound(TEXT("isometriccamera"),bIso);
                FWowClientPreferences::SetWorldOption(TEXT("isodontstarve"),bDontStarve);
                OnInterfaceOptionChanged.ExecuteIfBound(TEXT("isodontstarve"),bDontStarve);
                if(bIso && FWowClientPreferences::GetWorldOption(TEXT("vrmode")))
                {
                    FWowClientPreferences::SetWorldOption(TEXT("vrmode"),false);
                    OnInterfaceOptionChanged.ExecuteIfBound(TEXT("vrmode"),false);
                }
            })
            [SNew(STextBlock).Text(FText::FromString(Label)).Font(OptFont()).ColorAndOpacity(LoginOptionsText)];
    };
    if (!OnArtworkChanged.IsBound())
    AddExpTab(Loc(TEXT("Camera & Lens"), TEXT("镜头与景深"), TEXT("鏡頭與景深")), Loc(TEXT("Depth of field, lens effects and what is drawn on the camera. The same camera effects are also under Interface > Camera."), TEXT("景深、镜头特效以及特殊视角模式设置。"), TEXT("景深、鏡頭特效以及特殊視角模式設定。")), SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
			[
				SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Loc(TEXT("Blurs what is far from the focus point like a camera lens. Press Apply."), TEXT("模拟相机镜头景深，虚化焦点外的远景。需点击应用。"), TEXT("模擬相機鏡頭景深，虛化焦點外的遠景。需點擊套用。"))))
				.IsChecked_Lambda([this]() { return bPendingDepthOfField ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bPendingDepthOfField = State == ECheckBoxState::Checked; })
				[
					SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Depth of Field"), TEXT("景深效果"), TEXT("景深效果")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)
				]
			]
            + SVerticalBox::Slot().AutoHeight().Padding(20,3,0,0)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([this]() { return FText::FromString(FString::Printf(
                TEXT("%s: %.1fx"), *Loc(TEXT("Depth of Field strength"), TEXT("景深强度"), TEXT("景深強度")), PendingDepthOfFieldStrength)); }).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(20,3,0,3)
            [SNew(SWowStepSlider).IsEnabled_Lambda([this]() { return bPendingDepthOfField; })
                .Value_Lambda([this]() { return (PendingDepthOfFieldStrength - 0.5f) / 3.5f; })
                .OnValueChanged_Lambda([this](float Value) { PendingDepthOfFieldStrength = 0.5f + 3.5f * Value; })
                .ToolTip(WowTip(Loc(TEXT("Focus follows the centre of the camera. Higher values blur foreground and background more. Press Apply."), TEXT("焦点跟随画面中心，数值越高虚化越明显。需点击应用。"), TEXT("焦點跟隨畫面中心，數值越高虛化越明顯。需點擊套用。"))))]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Loc(TEXT("Test: set the focus distance and the sharp area yourself with the sliders below, instead of autofocus."), TEXT("测试：使用下方滑块手动指定对焦距离和清晰范围，替代自动对焦。"), TEXT("測試：使用下方滑桿手動指定對焦距離與清晰範圍，替代自動對焦。"))))
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("manualdof")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("manualdof"), S==ECheckBoxState::Checked);})
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Manual depth of field (test)"), TEXT("手动景深（测试）"), TEXT("手動景深（測試）")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Needs Depth of Field above. These controls apply immediately and override autofocus while the test is enabled."), TEXT("需先开启上方景深效果。开启后立即生效并覆盖自动对焦。"), TEXT("需先開啟上方景深效果。開啟後立即生效並覆蓋自動對焦。")))).Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(FString::Printf(TEXT("%s: %.1f m"), *Loc(TEXT("Focus distance"), TEXT("对焦距离"), TEXT("對焦距離")), FWowClientPreferences::GetFocusTestDistance()));}).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowStepSlider).ToolTip(WowTip(Loc(TEXT("Test: distance that is sharp when Manual depth of field is on."), TEXT("手动景深开启时的清晰对焦距离。"), TEXT("手動景深開啟時的清晰對焦距離。")))).IsEnabled_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("manualdof"));})
                .Value_Lambda([](){return FMath::Sqrt((FWowClientPreferences::GetFocusTestDistance()-0.5f)/99.5f);})
                .OnValueChanged_Lambda([](float V){FWowClientPreferences::SetFocusTestDistance(0.5f+99.5f*V*V);})]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(Loc(TEXT("Sharp region: %p% (narrow to wide)"), TEXT("清晰景深范围：%p%（窄到宽）"), TEXT("清晰景深範圍：%p%（窄到寬）")).Replace(TEXT("%p"), *FString::Printf(TEXT("%.0f"), FWowClientPreferences::GetFocusTestWidth()*100.0f)));}).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowStepSlider).ToolTip(WowTip(Loc(TEXT("Test: how deep the sharp area is around the focus distance."), TEXT("对焦距离前后的清晰范围深度。"), TEXT("對焦距離前後的清晰範圍深度。")))).IsEnabled_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("manualdof"));})
                .Value_Lambda([](){return FWowClientPreferences::GetFocusTestWidth();})
                .OnValueChanged_Lambda([](float V){FWowClientPreferences::SetFocusTestWidth(V);})]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("sunrays")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("sunrays"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("Glare rays around the sun, light beams past trees and mountains, and a camera lens flare. Applies immediately."), TEXT("开启阳光体积光束与镜头光晕效果，立即生效。"), TEXT("開啟陽光體積光束與鏡頭光暈效果，立即生效。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Sun rays and lens flare"), TEXT("阳光光束与镜头光晕"), TEXT("陽光光束與鏡頭光暈")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(OptionTip(TEXT("weatherlens")))
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("weatherlens"))?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([this](ECheckBoxState S){const bool bOn=S==ECheckBoxState::Checked; FWowClientPreferences::SetWorldOption(TEXT("weatherlens"),bOn); OnInterfaceOptionChanged.ExecuteIfBound(TEXT("weatherlens"),bOn);})
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Rain and melting snow on the camera"), TEXT("镜头雨滴与融雪效果"), TEXT("鏡頭雨滴與融雪效果")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(OptionTip(TEXT("wetlens")))
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("wetlens"))?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([this](ECheckBoxState S){const bool bOn=S==ECheckBoxState::Checked; FWowClientPreferences::SetWorldOption(TEXT("wetlens"),bOn); OnInterfaceOptionChanged.ExecuteIfBound(TEXT("wetlens"),bOn);})
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Camera drips after leaving water"), TEXT("离开水面后镜头水滴"), TEXT("離開水面後鏡頭水滴")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(OptionTip(TEXT("frostlens")))
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("frostlens"))?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([this](ECheckBoxState S){const bool bOn=S==ECheckBoxState::Checked; FWowClientPreferences::SetWorldOption(TEXT("frostlens"),bOn); OnInterfaceOptionChanged.ExecuteIfBound(TEXT("frostlens"),bOn);})
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Corner frost and blue tint in cold weather"), TEXT("寒冷天气边缘结霜与冷色调"), TEXT("寒冷天氣邊緣結霜與冷色調")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,8,0,2)
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Camera style"), TEXT("视角模式"), TEXT("視角模式")))).Font(OptFont(12)).ColorAndOpacity(LoginOptionsGold)]
            + SVerticalBox::Slot().AutoHeight().Padding(16,3,0,3)
            [CameraStyle(0, Loc(TEXT("Normal"), TEXT("标准视角"), TEXT("標準視角")), Loc(TEXT("The original WoW camera."), TEXT("原版魔兽世界第三人称视角。"), TEXT("原版魔獸世界第三人稱視角。")))]
            + SVerticalBox::Slot().AutoHeight().Padding(16,3,0,3)
            [CameraStyle(1, Loc(TEXT("Isometric (Diablo-style)"), TEXT("等距俯视角（暗黑风格）"), TEXT("等距俯視角（暗黑風格）")), Loc(TEXT("Fixed high camera at the true isometric angle; the wheel zooms. Roofs, ceilings and trees between you and the camera are cut away. Turns VR off."), TEXT("固定高角度俯视角，滚轮可缩放，遮挡视线的屋顶与树木自动隐藏。会关闭 VR。"), TEXT("固定高角度俯視角，滾輪可縮放，遮擋視線的屋頂與樹木自動隱藏。會關閉 VR。")))]
            + SVerticalBox::Slot().AutoHeight().Padding(16,3,0,3)
            [CameraStyle(2, Loc(TEXT("Don't Starve (top-down 2D look)"), TEXT("饥荒风格（2D 俯视感）"), TEXT("饑荒風格（2D 俯視感）")), Loc(TEXT("Bird's-eye view from far away with a narrow lens: fixed angle, no zoom and no turning, as flat and 2D as possible. Turns VR off."), TEXT("远距窄焦距俯视角，固定角度呈现平面 2D 观感。会关闭 VR。"), TEXT("遠距窄焦距俯視角，固定角度呈現平面 2D 觀感。會關閉 VR。")))]
            + SVerticalBox::Slot().AutoHeight().Padding(16,3,0,3)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(FWowVRSupport::IsActive()
                ? Loc(TEXT("VR is on - it is a camera style too (Virtual Reality tab); picking one above turns it off."), TEXT("当前已开启 VR，选择上方视角模式将会关闭 VR。"), TEXT("目前已開啟 VR，選擇上方視角模式將會關閉 VR。"))
                : Loc(TEXT("VR (Virtual Reality tab) is a camera style too; turning it on turns these off."), TEXT("虚拟现实（VR 分页）同样属于视角模式，开启 VR 会关闭以上模式。"), TEXT("虛擬實境（VR 分頁）同樣屬於視角模式，開啟 VR 會關閉以上模式。")));}).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(16,0,0,3)
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Isometric and Don't Starve: right-click to move or act, left-click to target. Turn with right-drag, middle mouse or your Turn Left/Right keys (also Key Bindings > Camera Functions)."), TEXT("等距/饥荒视角：右键移动或交互，左键选中目标，按住右键/中键拖动或左右转向键旋转视角。"), TEXT("等距/饑荒視角：右鍵移動或互動，左鍵選取目標，按住右鍵/中鍵拖曳或左右轉向鍵旋轉視角。")))).Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)]
    );
    AddExpTab(Loc(TEXT("World & Sky"), TEXT("世界与天空"), TEXT("世界與天空")), Loc(TEXT("Lighting, sky, sun and moon, and how the world is drawn."), TEXT("光照、天空、日月以及世界渲染方式。"), TEXT("光照、天空、日月以及世界渲染方式。")), SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Loc(TEXT("Darker nights and shadows, closer to real light. Off: the brighter classic look."), TEXT("更深邃真实的夜晚与阴影；关闭则保持原版明亮风格。"), TEXT("更深邃真實的夜晚與陰影；關閉則保持原版明亮風格。"))))
                .IsChecked_Lambda([this](){return bPendingDarkerLighting ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([this](ECheckBoxState S){bPendingDarkerLighting=S==ECheckBoxState::Checked;})
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Darker, more realistic lighting"), TEXT("更暗、更真实的光照"), TEXT("更暗、更真實的光照")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("realisticmoon")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("realisticmoon"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("On: the moon rises and sets at the real times for today's phase, so some nights have no moon until after midnight. Off: the moon is always up at night, opposite the sun. Applies immediately."), TEXT("开启：月亮按现实月相真实升落；关闭：夜晚月亮始终与太阳相对挂在空中。立即生效。"), TEXT("開啟：月亮依現實月相真實升落；關閉：夜晚月亮始終與太陽相對高掛空中。立即生效。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Realistic moon rise/set"), TEXT("真实月亮升落"), TEXT("真實月亮升落")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("cumulusclouds")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("cumulusclouds"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("Real 3D cumulus clouds: separate heaps with flat grey bases and bright billowing tops, towering up in storms. Off: the smoother, flatter cloud layer. Applies immediately."), TEXT("开启立体 3D 积云；关闭则使用较平缓的云层。立即生效。"), TEXT("開啟立體 3D 積雲；關閉則使用較平緩的雲層。立即生效。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Realistic cumulus clouds"), TEXT("真实 3D 积云"), TEXT("真實 3D 積雲")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("shortrangeao")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("shortrangeao"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("Lumen contact shadows: soft darkening in corners, folds and under objects. Turn off if you see grey dotted bands moving on snow or open ground. Applies immediately."), TEXT("Lumen 接触阴影（环境光遮蔽）：增强角落与物体底部的柔和阴影。立即生效。"), TEXT("Lumen 接觸陰影（環境光遮蔽）：增強角落與物體底部的柔和陰影。立即生效。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Contact shadows (ambient occlusion)"), TEXT("接触阴影（环境光遮蔽）"), TEXT("接觸陰影（環境光遮蔽）")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("portalculling")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("portalculling"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("As the original client does: a building's rooms and Stormwind's districts are drawn only when you are in them or see them through a door, gate or opening. Fixes the doubled gate towers seen from the streets. Off: every part is drawn (for example when flying over a city in the offline editor). Applies immediately."), TEXT("与原版客户端一致，仅渲染当前可见的室内与传送门区域。立即生效。"), TEXT("與原版客戶端一致，僅渲染目前可見的室內與傳送門區域。立即生效。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Original room and portal visibility"), TEXT("原版室内与传送门裁剪"), TEXT("原版室內與傳送門裁剪")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("hidekeepbackdrop")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("hidekeepbackdrop"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("Stormwind Keep has a low-detail mountain behind it, so from Elwynn the keep seems to stand on a mountain. Inside the city it shows as a dark smudge over the keep (the original client draws it too). On: hidden while you are in the city, still shown from outside. Needs room and portal visibility on. Applies immediately."), TEXT("在暴风城内隐藏暴风要塞后方的低精度暗色山脉贴图，避免遮挡石墙。立即生效。"), TEXT("在暴風城內隱藏暴風要塞後方的低精度暗色山脈貼圖，避免遮擋石牆。立即生效。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Stone wall instead of the dark mountain backdrop over Stormwind Keep"), TEXT("以石墙替代暴风要塞上方的暗色山脉背景"), TEXT("以石牆取代暴風要塞上方的暗色山脈背景")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("stonereliefwalls")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("stonereliefwalls"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("Experimental. Stone and brick walls get a 3D relief: the gaps between the stones are pressed in. Off: the flat original textures. Restart the game after changing it."), TEXT("实验功能：为石墙与砖墙生成 3D 凹凸浮雕效果。更改后需重启游戏。"), TEXT("實驗功能：為石牆與磚牆產生 3D 凹凸浮雕效果。更改後需重啟遊戲。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Stone relief on walls (experimental)"), TEXT("石墙立体浮雕（实验）"), TEXT("石牆立體浮雕（實驗）")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("stonereliefground")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("stonereliefground"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("Experimental. Cobbled streets, sidewalks, flagstone and stone floors and cobbled roads get a 3D relief: the gaps between the stones are pressed in. Still rough at the stone edges; off by default. Off: the flat original textures. Restart the game after changing it."), TEXT("实验功能：为石板街道与地面生成 3D 凹凸浮雕效果（默认关闭）。更改后需重启游戏。"), TEXT("實驗功能：為石板街道與地面產生 3D 凹凸浮雕效果（預設關閉）。更改後需重啟遊戲。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Stone relief on streets and ground (experimental)"), TEXT("街道与地面石块浮雕（实验）"), TEXT("街道與地面石塊浮雕（實驗）")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("subtlenormals")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("subtlenormals"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("Experimental. Computes subtle micro-surface normals in the shader (Sobel luminance gradient) from original diffuse textures on terrain and opaque buildings/objects. Tune strength via wow.SubtleNormalStrength. Applies immediately."), TEXT("实验功能：在着色器中通过 Sobel 亮度梯度实时从原版贴图推算微弱法线（地形与建筑/物体）。可通过 wow.SubtleNormalStrength 调整强度，立即生效。"), TEXT("實驗功能：在著色器中透過 Sobel 亮度梯度即時從原版貼圖推算微弱法線（地形與建築／物件）。可透過 wow.SubtleNormalStrength 調整強度，立即生效。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Subtle surface normals from textures (Sobel, experimental)"), TEXT("着色器微弱法线贴图推算（Sobel，实验）"), TEXT("著色器微弱法線貼圖推算（Sobel，實驗）")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,10,0,3)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(FString::Printf(TEXT("%s: %.0f%%"), *Loc(TEXT("Moon size"), TEXT("月亮大小"), TEXT("月亮大小")), FWowClientPreferences::GetMoonScale()*100.0f));}).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowStepSlider)
                .ToolTip(WowTip(Loc(TEXT("Size of the moon in the sky, 100 to 500 %."), TEXT("天空中月亮的大小（100%-500%）。"), TEXT("天空中月亮的大小（100%-500%）。"))))
                .Value_Lambda([](){return (FWowClientPreferences::GetMoonScale()-1.0f)/4.0f;})
                .OnValueChanged_Lambda([](float V){FWowClientPreferences::SetMoonScale(1.0f+4.0f*V);})]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(FString::Printf(TEXT("%s: %.0f%%"), *Loc(TEXT("Sun size"), TEXT("太阳大小"), TEXT("太陽大小")), FWowClientPreferences::GetSunScale()*100.0f));}).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowStepSlider)
                .ToolTip(WowTip(Loc(TEXT("Size of the sun in the sky, 100 to 1000 %. A bigger sun also gives softer shadows."), TEXT("天空中太阳的大小（100%-1000%），太阳越大阴影越柔和。"), TEXT("天空中太陽的大小（100%-1000%），太陽越大陰影越柔和。"))))
                .Value_Lambda([](){return (FWowClientPreferences::GetSunScale()-1.0f)/9.0f;})
                .OnValueChanged_Lambda([](float V){FWowClientPreferences::SetSunScale(1.0f+9.0f*V);})]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Applies immediately. A bigger sun also gives softer shadows. For a photographic moon, put a moon colour map at Sky\\Moon.jpg in the client folder (restart to load)."), TEXT("立即生效。太阳越大阴影越柔和。如需高清摄影月亮贴图，可将贴图放置于 User\\Sky\\Moon.jpg 并重启。"), TEXT("立即生效。太陽越大陰影越柔和。如需高畫質攝影月亮貼圖，可將貼圖放置於 User\\Sky\\Moon.jpg 並重啟。")))).Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)]
    );
    AddExpTab(Loc(TEXT("Weather"), TEXT("天气"), TEXT("天氣")), Loc(TEXT("Zone atmosphere, weather strength and weather on the camera."), TEXT("区域大气雾效、天气强度与镜头天气效果。"), TEXT("區域大氣霧效、天氣強度與鏡頭天氣效果。")), SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0,3,0,2)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){ const auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.DistanceFog")); const float V=C?C->GetFloat():1.f;
                return FText::FromString(V<0.01f
                    ? Loc(TEXT("Distance fog: off (light haze only)"), TEXT("远景雾：关闭（仅保留薄雾）"), TEXT("遠景霧：關閉（僅保留薄霧）"))
                    : Loc(TEXT("Distance fog: %p% of WoW's (hides far mountains in the sky colour)"), TEXT("远景雾：原版浓度的 %p%"), TEXT("遠景霧：原版濃度的 %p%")).Replace(TEXT("%p"), *FString::Printf(TEXT("%.0f"), V*100.f))); }).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(0,2,0,6)
            [SNew(SWowStepSlider).ToolTip(WowTip(Loc(TEXT("How much far land fades into the sky colour, compared with the original game. 0 = off (light haze only), 100 % = as in WoW, up to 200 % thicker."), TEXT("远景淡入天空颜色的浓度：0=关闭，100%=与原版一致，最高 200%。"), TEXT("遠景淡入天空顏色的濃度：0=關閉，100%=與原版一致，最高 200%。"))))
                .Value_Lambda([](){ const auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.DistanceFog")); return FMath::Clamp((C?C->GetFloat():1.f)/2.f,0.f,1.f); })
                .OnValueChanged_Lambda([](float V){ const float Fog=FMath::RoundToFloat(V*20.f)/10.f;
                    if(auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("wow.DistanceFog"))) C->Set(Fog,ECVF_SetByCode);
                    if(GConfig){GConfig->SetFloat(TEXT("WowUnreal.ClientPreferences"),TEXT("DistanceFog"),Fog,GGameUserSettingsIni);GConfig->Flush(false,GGameUserSettingsIni);} })]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Loc(TEXT("Light patchy haze, dust or cold mist that fits the zone. No permanent rain."), TEXT("符合区域氛围的微弱薄雾、沙尘或寒雾，立即生效。"), TEXT("符合區域氛圍的微弱薄霧、沙塵或寒霧，立即生效。"))))
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("ambientweather"))?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("ambientweather"),S==ECheckBoxState::Checked);})
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Subtle zone atmosphere"), TEXT("区域微弱大气氛围"), TEXT("區域微弱大氣氛圍")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Patchy outdoor haze, dust or cold mist. No permanent rain. Enable Volumetric Fog in Video for sunlight scattering. Applies immediately."), TEXT("开启户外薄雾、沙尘或寒雾。在视频选项中开启体积雾可获得阳光散射效果。立即生效。"), TEXT("開啟戶外薄霧、沙塵或寒霧。在影像選項中開啟體積霧可獲得陽光散射效果。立即生效。")))).Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("extremeweather")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("extremeweather"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("Experimental. On: the weather can become extreme - heavy blizzards, thick sandstorms and strong thunderstorms, up to full strength with strong winds. Off: all weather stays at most 30 % strong."), TEXT("实验功能：允许出现极端强暴风雪、沙尘暴与强雷暴。关闭则天气强度上限为 30%。"), TEXT("實驗功能：允許出現極端強暴風雪、沙塵暴與強雷雨。關閉則天氣強度上限為 30%。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Extreme weather"), TEXT("极端天气"), TEXT("極端天氣")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(OptionTip(TEXT("weatherlens")))
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("weatherlens"))?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([this](ECheckBoxState S){const bool bOn=S==ECheckBoxState::Checked; FWowClientPreferences::SetWorldOption(TEXT("weatherlens"),bOn); OnInterfaceOptionChanged.ExecuteIfBound(TEXT("weatherlens"),bOn);})
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Rain and melting snow on the camera"), TEXT("镜头雨滴与融雪效果"), TEXT("鏡頭雨滴與融雪效果")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(OptionTip(TEXT("wetlens")))
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("wetlens"))?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([this](ECheckBoxState S){const bool bOn=S==ECheckBoxState::Checked; FWowClientPreferences::SetWorldOption(TEXT("wetlens"),bOn); OnInterfaceOptionChanged.ExecuteIfBound(TEXT("wetlens"),bOn);})
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Camera drips after leaving water"), TEXT("离开水面后镜头水滴"), TEXT("離開水面後鏡頭水滴")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(OptionTip(TEXT("frostlens")))
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("frostlens"))?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([this](ECheckBoxState S){const bool bOn=S==ECheckBoxState::Checked; FWowClientPreferences::SetWorldOption(TEXT("frostlens"),bOn); OnInterfaceOptionChanged.ExecuteIfBound(TEXT("frostlens"),bOn);})
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Corner frost and blue tint in cold weather"), TEXT("寒冷天气边缘结霜与冷色调"), TEXT("寒冷天氣邊緣結霜與冷色調")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
    );
    AddExpTab(Loc(TEXT("Effects"), TEXT("特效"), TEXT("特效")), Loc(TEXT("Highlights in the world, the immersive interface and the dressing room."), TEXT("世界高亮提示、沉浸式界面与试衣间增强功能。"), TEXT("世界高亮提示、沉浸式介面與試衣間增強功能。")), SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Loc(TEXT("Herbs, ore, chests and quest objects get a glint so they are easier to see."), TEXT("草药、矿点、宝箱与任务物品显示微光闪烁，便于发现。"), TEXT("草藥、礦點、寶箱與任務物品顯示微光閃爍，便於發現。"))))
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("questsparkles")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("questsparkles"), S==ECheckBoxState::Checked);})
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Sparkles on quest objects and gathering nodes"), TEXT("任务物品与采集点闪光提示"), TEXT("任務物品與採集點閃光提示")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("lootbeam")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("lootbeam"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("On: a pillar of light over every corpse you can still loot, coloured by its best item (servers with mod-loot-beam colour it before you open the loot). Off: the original WoW loot sparkles."), TEXT("开启：可拾取尸体上方显示按最高品质着色的光柱；关闭：原版拾取闪光。"), TEXT("開啟：可拾取屍體上方顯示依最高品質著色的光柱；關閉：原版拾取閃光。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Loot beams"), TEXT("战利品光柱"), TEXT("戰利品光柱")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("immersiveui")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("immersiveui"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("Experimental. While you move, the interface fades away and only the minimap stays faintly visible. In combat only the action bars and unit frames stay, at 40 %. Standing still out of combat, or typing in the chat, shows everything. Open windows are never hidden."), TEXT("实验功能：移动时自动淡出大部分界面，停步或聊天时恢复显示。"), TEXT("實驗功能：移動時自動淡出大部分介面，停步或聊天時恢復顯示。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Immersive interface (experimental)"), TEXT("沉浸式自动隐藏界面（实验）"), TEXT("沉浸式自動隱藏介面（實驗）")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("mountpreview")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("mountpreview"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("On: Ctrl-click a mount (Auction House, bags, links) to see it in the dressing room. The original 3.3.5 dressing room shows gear only."), TEXT("开启：Ctrl+左键点击坐骑即可在试衣间中预览。"), TEXT("開啟：Ctrl+左鍵點擊坐騎即可在試衣間中預覽。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Mount preview in the dressing room"), TEXT("试衣间支持坐骑预览"), TEXT("試衣間支援坐騎預覽")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
    );
    AddExpTab(Loc(TEXT("Character"), TEXT("角色"), TEXT("角色")), Loc(TEXT("Collision, first person and standing up."), TEXT("碰撞体积、第一人称沉浸体验与起立动作设置。"), TEXT("碰撞體積、第一人稱沉浸體驗與起立動作設定。")), SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Loc(TEXT("You bump into NPCs, creatures and players instead of walking through them."), TEXT("与 NPC、怪物及其他玩家产生实体碰撞而非直接穿过。"), TEXT("與 NPC、怪物及其他玩家產生實體碰撞而非直接穿過。"))))
                .IsChecked_Lambda([this](){return bPendingEntityCollision ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([this](ECheckBoxState S){bPendingEntityCollision=S==ECheckBoxState::Checked;})
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Collision with NPCs, creatures and players"), TEXT("与 NPC、生物和玩家开启碰撞"), TEXT("與 NPC、生物與玩家開啟碰撞")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Loc(TEXT("The close-in view with your body visible when you look down (mouse wheel all the way in gives the view from your character's eyes), on the monitor and in VR."), TEXT("拉近至第一人称视角时低头可见角色身体。"), TEXT("拉近至第一人稱視角時低頭可見角色身體。"))))
                .IsChecked_Lambda([this](){return bPendingFirstPerson ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([this](ECheckBoxState S){bPendingFirstPerson=S==ECheckBoxState::Checked;})
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("First-person immersion"), TEXT("第一人称沉浸视角"), TEXT("第一人稱沉浸視角")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle()).ToolTip(WowTip(Loc(TEXT("Test: your helmet model stays visible in first person (it can block the view)."), TEXT("测试：第一人称视角下保留已装备头盔的 3D 模型（可能遮挡视野）。"), TEXT("測試：第一人稱視角下保留已裝備頭盔的 3D 模型（可能遮擋視野）。"))))
                .IsChecked_Lambda([this](){return bPendingHelmetView ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([this](ECheckBoxState S){bPendingHelmetView=S==ECheckBoxState::Checked;})
                .IsEnabled_Lambda([this](){return bPendingFirstPerson;})
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Show equipped 3D helmet in first person (test)"), TEXT("第一人称显示 3D 头盔（测试）"), TEXT("第一人稱顯示 3D 頭盔（測試）")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("rootedstandup")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("rootedstandup"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("Moving while seated plays the stand-up animation first and holds you in place until you are on your feet. Off = original WoW (instant stand). Applies immediately."), TEXT("坐下时移动会先播完站起动画再开始移动；关闭则为原版瞬间站起。立即生效。"), TEXT("坐下時移動會先播完站起動畫再開始移動；關閉則為原版瞬間站起。立即生效。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Stand up before moving (rooted while getting up)"), TEXT("站起动画结束后再移动"), TEXT("站起動畫結束後再移動")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [ExpCheck(TEXT("headlook"), Loc(TEXT("Character looks at target / camera direction"), TEXT("角色头部转向目标 / 镜头方向"), TEXT("角色頭部轉向目標 / 鏡頭方向")), Loc(TEXT("Your character turns its head towards your target, or where the camera looks. Also under Interface > Camera."), TEXT("角色头部会转向目标或镜头方向。"), TEXT("角色頭部會轉向目標或鏡頭方向。")), false)]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [ExpCheck(TEXT("noautoretaliate"), Loc(TEXT("Attack back when attacked"), TEXT("受到攻击时自动反击"), TEXT("受到攻擊時自動反擊")), Loc(TEXT("On (as in the original client): when something hits you while you are not fighting, your character turns to it and attacks back. Off: you keep doing what you were doing."), TEXT("开启（与原版一致）：非战斗状态下被攻击时自动反击。"), TEXT("開啟（與原版一致）：非戰鬥狀態下被攻擊時自動反擊。")), true)]
    );
    if (!OnArtworkChanged.IsBound())
    AddExpTab(Loc(TEXT("Classes"), TEXT("职业特性"), TEXT("職業特性")), Loc(TEXT("Options for one class or race. Each heading says who it is for."), TEXT("针对特定职业或种族的实验性效果设置。"), TEXT("針對特定職業或種族的實驗性效果設定。")), SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0,2,0,2)
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("All classes"), TEXT("全部职业"), TEXT("全部職業")))).Font(OptFont(12)).ColorAndOpacity(LoginOptionsGold)]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3,0,6)
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("How stealthed players look - yours and stealthed party members."), TEXT("潜行玩家（自己及队友）的视觉表现样式。"), TEXT("潛行玩家（自己及隊友）的視覺表現樣式。")))).Font(OptFont()).AutoWrapText(true).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(16,3,0,3)
            [StealthLook(nullptr, Loc(TEXT("Shadow cloak"), TEXT("暗影斗篷（默认）"), TEXT("暗影斗篷（預設）")), Loc(TEXT("The default: a stealthed player is a dark, see-through shadow."), TEXT("默认样式：潜行玩家呈现暗色半透明暗影效果。"), TEXT("預設樣式：潛行玩家呈現暗色半透明暗影效果。")))]
            + SVerticalBox::Slot().AutoHeight().Padding(16,3,0,3)
            [StealthLook(TEXT("stealthclassic"), Loc(TEXT("Classic"), TEXT("经典原版"), TEXT("經典原版")), Loc(TEXT("As in the original client: a stealthed player is just see-through."), TEXT("与原版一致：仅呈半透明显示。"), TEXT("與原版一致：僅呈半透明顯示。")))]
            + SVerticalBox::Slot().AutoHeight().Padding(16,3,0,3)
            [StealthLook(TEXT("stealthpredator"), Loc(TEXT("Predator"), TEXT("光学迷彩"), TEXT("光學迷彩")), Loc(TEXT("A stealthed player bends the light behind them, like a heat shimmer."), TEXT("铁血战士风格的光线折射迷彩效果。"), TEXT("終極戰士風格的光線折射迷彩效果。")))]
            + SVerticalBox::Slot().AutoHeight().Padding(16,3,0,3)
            [StealthLook(TEXT("stealthshadowonly"), Loc(TEXT("Shadow only"), TEXT("仅地面影子"), TEXT("僅地面影子")), Loc(TEXT("A stealthed player shows only as their shadow on the ground."), TEXT("潜行时仅在地面留下影子。"), TEXT("潛行時僅在地面留下影子。")))]
            + SVerticalBox::Slot().AutoHeight().Padding(0,14,0,2)
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Rogue, Druid, Night Elf (Shadowmeld)"), TEXT("盗贼、德鲁伊、暗夜精灵（影遁）"), TEXT("盜賊、德魯伊、夜精靈（影遁）")))).Font(OptFont(12)).ColorAndOpacity(LoginOptionsGold)]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [ExpCheck(TEXT("stealthdetectrange"), Loc(TEXT("Show enemy detection range while stealthed"), TEXT("潜行时显示敌人侦测范围"), TEXT("潛行時顯示敵人偵測範圍")), Loc(TEXT("While you are stealthed, a cone in front of each nearby enemy shows how close you can get: blue safe, amber may notice you, red seen."), TEXT("潜行时在附近敌人前方显示锥形侦测范围：蓝=安全，黄=警戒，红=已发现。"), TEXT("潛行時在附近敵人前方顯示錐形偵測範圍：藍=安全，黃=警戒，紅=已發現。")), false)]
    );
    AddExpTab(Loc(TEXT("HD Models"), TEXT("高清模型"), TEXT("高畫質模型")), Loc(TEXT("HD models from patch-H / HD data. Greyed out without HD data."), TEXT("使用 patch-H / HD 数据包中的高清角色与 NPC 模型。无高清包时为灰色不可用。"), TEXT("使用 patch-H / HD 資料包中的高畫質角色與 NPC 模型。無高畫質包時為灰色無法使用。")), SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsEnabled_Lambda([](){return FMpqManager::AnyHDDataAvailable();})
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("hdcharacters")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("hdcharacters"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("On: your own character uses the HD model from the HD pack in dist\\Data\\HD (an .MPQ such as patch-HD.MPQ plus its HD_Data textures; stock models stay untouched). Greyed out when no HD pack is installed. Takes effect the next time your model is built (log in again or change gear). Off, or HD data missing: the original model."), TEXT("开启后玩家角色将使用高清模型包中的模型。重新登录或更换装备后生效。"), TEXT("開啟後玩家角色將使用高畫質模型包中的模型。重新登入或更換裝備後生效。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("HD character model (experimental)"), TEXT("高清玩家角色模型（实验）"), TEXT("高畫質玩家角色模型（實驗）")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(16,3,0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsEnabled_Lambda([](){return FMpqManager::AnyHDDataAvailable();})
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("hdnpcs")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("hdnpcs"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("On: humanoid NPCs (guards, vendors, quest givers of the playable races) switch to the HD model. To keep the frame rate up they are swapped one at a time, nearest first, while you stand still - so a busy city fills in over a few minutes. In photo mode and on loading screens they are swapped much faster. Needs the HD data (see HD character model)."), TEXT("开启后人形 NPC 将逐步切换为高清模型以保持帧率平稳。需安装高清模型包。"), TEXT("開啟後人形 NPC 將逐步切換為高畫質模型以維持幀率平穩。需安裝高畫質模型包。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("NPC HD models (swapped over time)"), TEXT("NPC 高清模型（分批替换）"), TEXT("NPC 高畫質模型（分批替換）")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(16,3,0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsEnabled_Lambda([](){return FMpqManager::AnyHDDataAvailable();})
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("hdplayers")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("hdplayers"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("On: other players switch to the HD model. To keep the frame rate up they are swapped one at a time, nearest first, while you stand still. In photo mode (a guild photo) and on loading screens (entering a dungeon with your group) they are swapped much faster. Needs the HD data (see HD character model)."), TEXT("开启后其他玩家角色将逐步切换为高清模型。需安装高清模型包。"), TEXT("開啟後其他玩家角色將逐步切換為高畫質模型。需安裝高畫質模型包。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Player HD models (swapped over time)"), TEXT("其他玩家高清模型（分批替换）"), TEXT("其他玩家高畫質模型（分批替換）")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
    );
    if (!OnArtworkChanged.IsBound())
    AddExpTab(Loc(TEXT("Virtual Reality"), TEXT("虚拟现实 (VR)"), TEXT("虛擬實境 (VR)")), Loc(TEXT("Headset mode, comfort and VR graphics."), TEXT("VR 头显模式、防晕眩舒适度与 VR 画质设置。"), TEXT("VR 頭戴裝置模式、防暈眩舒適度與 VR 畫質設定。")), SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("vrmode")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S)
                {
                    FWowClientPreferences::SetWorldOption(TEXT("vrmode"), S==ECheckBoxState::Checked);
                    if(S==ECheckBoxState::Checked)
                    {
                        FWowClientPreferences::SetWorldOption(TEXT("isometriccamera"), false);
                        FWowClientPreferences::SetWorldOption(TEXT("isodontstarve"), false);
                    }
                })
                .ToolTip(WowTip(Loc(TEXT("Seated VR preview through OpenXR (SteamVR, Meta, Virtual Desktop ...). Works in the game world; login and character screens stay on the monitor. Ctrl+Shift+V switches VR on/off at any time. Not remembered: every launch starts with VR off. The interface is shown on panels around you."), TEXT("通过 OpenXR 启用坐姿 VR 预览。按 Ctrl+Shift+V 可随时切换，重启后默认关闭。"), TEXT("透過 OpenXR 啟用坐姿 VR 預覽。按 Ctrl+Shift+V 可隨時切換，重啟後預設關閉。"))))
                [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(FWowVRSupport::IsActive()
                    ? Loc(TEXT("VR headset (preview) - active"), TEXT("VR 头显（预览）- 已激活"), TEXT("VR 頭戴裝置（預覽）- 已啟用"))
                    : FWowVRSupport::IsHeadsetAvailable()
                        ? Loc(TEXT("VR headset (preview)"), TEXT("VR 头显（预览）"), TEXT("VR 頭戴裝置（預覽）"))
                        : Loc(TEXT("VR headset (preview) - no headset found"), TEXT("VR 头显（预览）- 未检测到设备"), TEXT("VR 頭戴裝置（預覽）- 未偵測到裝置")));}).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(16,3,0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([this](){return bPendingFirstPerson && FWowClientPreferences::GetWorldOption(TEXT("vrfirstperson")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([this](ECheckBoxState S){const bool bOn=S==ECheckBoxState::Checked; if(bOn) bPendingFirstPerson=true; FWowClientPreferences::SetWorldOption(TEXT("vrfirstperson"), bOn);})
                .ToolTip(WowTip(Loc(TEXT("On: the headset view is always first person, with your own body visible when you look down (the head is hidden). Off: the mouse wheel zooms out to third person as on the monitor. Needs First-person immersion (switches it on)."), TEXT("开启：VR 始终保持第一人称；关闭：可用滚轮拉远至第三人称。"), TEXT("開啟：VR 始終保持第一人稱；關閉：可用滾輪拉遠至第三人稱。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("VR: first person only"), TEXT("VR：仅第一人称"), TEXT("VR：僅第一人稱")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(16,3,0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("vrmousepointer")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("vrmousepointer"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("Off: your head aims - the crosshair sits in the middle of the view, and clicks on the world act on what it covers. On: the mouse aims - the crosshair follows the mouse in the world and turns into the normal mouse pointer over the interface panels."), TEXT("开启后使用鼠标瞄准，而非头部朝向瞄准。"), TEXT("開啟後使用滑鼠瞄準，而非頭部朝向瞄準。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("VR: aim with the mouse instead of the head"), TEXT("VR：使用鼠标而非头部瞄准"), TEXT("VR：使用滑鼠而非頭部瞄準")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(16,3,0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("vrdwellclick")) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowClientPreferences::SetWorldOption(TEXT("vrdwellclick"), S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("Experimental. Rest the crosshair on a creature, player or object, or on a button of the interface panels: a ring fills around it and, when full, it is clicked."), TEXT("实验功能：注视目标或界面按钮一段时间自动触发点击。"), TEXT("實驗功能：注視目標或介面按鈕一段時間自動觸發點擊。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("VR: stare-to-click (experimental)"), TEXT("VR：凝视点击（实验）"), TEXT("VR：凝視點擊（實驗）")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(32,3,0,0)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(FString::Printf(TEXT("%s: %.1f s"), *Loc(TEXT("Stare time"), TEXT("凝视触发时间"), TEXT("凝視觸發時間")), FWowClientPreferences::GetVrDwellTime()));}).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(32,3,0,3)
            [SNew(SWowStepSlider)
                .IsEnabled_Lambda([](){return FWowClientPreferences::GetWorldOption(TEXT("vrdwellclick"));})
                .ToolTip(WowTip(Loc(TEXT("How long you must keep looking at something before stare-to-click clicks it: 0.5 to 2 seconds."), TEXT("凝视点击所需的注视时长（0.5-2 秒）。"), TEXT("凝視點擊所需的注視時長（0.5-2 秒）。"))))
                .Value_Lambda([](){return (FWowClientPreferences::GetVrDwellTime()-0.5f)/1.5f;})
                .OnValueChanged_Lambda([](float V){FWowClientPreferences::SetVrDwellTime(0.5f+1.5f*V);})]
            + SVerticalBox::Slot().AutoHeight().Padding(16,8,0,0)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(Loc(TEXT("VR graphics: "), TEXT("VR 画质："), TEXT("VR 畫質：")) + (FWowVRComfort::GetGraphicsLevel()==0 ? Loc(TEXT("Performance"), TEXT("性能"), TEXT("效能")) : FWowVRComfort::GetGraphicsLevel()==2 ? Loc(TEXT("Full"), TEXT("完整"), TEXT("完整")) : FWowVRComfort::GetGraphicsLevel()==3 ? Loc(TEXT("Potato"), TEXT("极速"), TEXT("極速")) : Loc(TEXT("Balanced"), TEXT("平衡"), TEXT("平衡"))));}).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(12,3,0,3)
            [SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().Padding(4,0)
                [MakeOptionButton(Loc(TEXT("Potato"), TEXT("极速"), TEXT("極速")), FOnClicked::CreateLambda([](){FWowVRComfort::SetGraphicsLevel(3); return FReply::Handled();}), Loc(TEXT("Performance plus medium shadows, and Unreal's own upscaler (from 60 %) instead of FSR. Fastest."), TEXT("最快预设：中等阴影与内置超采样。"), TEXT("最快預設：中等陰影與內建超採樣。")))]
                + SHorizontalBox::Slot().AutoWidth().Padding(4,0)
                [MakeOptionButton(Loc(TEXT("Performance"), TEXT("性能"), TEXT("效能")), FOnClicked::CreateLambda([](){FWowVRComfort::SetGraphicsLevel(0); return FReply::Handled();}), Loc(TEXT("Balanced plus medium shadows. FSR stays on. Only while the headset is on."), TEXT("性能预设：中等阴影并保留 FSR。"), TEXT("效能預設：中等陰影並保留 FSR。")))]
                + SHorizontalBox::Slot().AutoWidth().Padding(4,0)
                [MakeOptionButton(Loc(TEXT("Balanced"), TEXT("平衡"), TEXT("平衡")), FOnClicked::CreateLambda([](){FWowVRComfort::SetGraphicsLevel(1); return FReply::Handled();}), Loc(TEXT("Shadow maps instead of ray-traced shadows, slightly cheaper global illumination, no cloud shadows. Recommended."), TEXT("推荐预设：在画质与帧率之间取得平衡。"), TEXT("推薦預設：在畫質與幀率之間取得平衡。")))]
                + SHorizontalBox::Slot().AutoWidth().Padding(4,0)
                [MakeOptionButton(Loc(TEXT("Full"), TEXT("完整"), TEXT("完整")), FOnClicked::CreateLambda([](){FWowVRComfort::SetGraphicsLevel(2); return FReply::Handled();}), Loc(TEXT("Same graphics as on the monitor. Best picture, heaviest."), TEXT("与桌面画质一致，效果最佳但负载最高。"), TEXT("與桌面畫質一致，效果最佳但負載最高。")))]
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(16,8,0,0)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(Loc(TEXT("VR comfort: "), TEXT("VR 舒适度："), TEXT("VR 舒適度：")) + (FWowVRComfort::GetPreset()==EWowVRComfortPreset::Comfortable ? Loc(TEXT("Comfortable"), TEXT("舒适"), TEXT("舒適")) : FWowVRComfort::GetPreset()==EWowVRComfortPreset::Balanced ? Loc(TEXT("Balanced"), TEXT("平衡"), TEXT("平衡")) : FWowVRComfort::GetPreset()==EWowVRComfortPreset::Immersive ? Loc(TEXT("Immersive"), TEXT("沉浸"), TEXT("沉浸")) : Loc(TEXT("Custom"), TEXT("自定义"), TEXT("自訂"))));}).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(12,3,0,3)
            [SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().Padding(4,0)
                [MakeOptionButton(Loc(TEXT("Comfortable"), TEXT("舒适"), TEXT("舒適")), FOnClicked::CreateLambda([](){FWowVRComfort::ApplyPreset(EWowVRComfortPreset::Comfortable); return FReply::Handled();}), Loc(TEXT("For people who get motion-sick: turning in steps, strong dark edge while moving, gentle start/stop, no depth of field in the headset."), TEXT("适合易晕眩玩家：分段转向、移动暗角与柔和加减速。"), TEXT("適合易暈眩玩家：分段轉向、移動暗角與柔和加減速。")))]
                + SHorizontalBox::Slot().AutoWidth().Padding(4,0)
                [MakeOptionButton(Loc(TEXT("Balanced"), TEXT("平衡"), TEXT("平衡")), FOnClicked::CreateLambda([](){FWowVRComfort::ApplyPreset(EWowVRComfortPreset::Balanced); return FReply::Handled();}), Loc(TEXT("Smooth turning, light dark edge, lean over your chest when looking down."), TEXT("平滑转向与轻微暗角。"), TEXT("平滑轉向與輕微暗角。")))]
                + SHorizontalBox::Slot().AutoWidth().Padding(4,0)
                [MakeOptionButton(Loc(TEXT("Immersive"), TEXT("沉浸"), TEXT("沉浸")), FOnClicked::CreateLambda([](){FWowVRComfort::ApplyPreset(EWowVRComfortPreset::Immersive); return FReply::Handled();}), Loc(TEXT("Smooth turning, no dark edge, look furthest down, depth of field in the headset."), TEXT("平滑转向、无暗角并开启头显景深。"), TEXT("平滑轉向、無暗角並開啟頭戴裝置景深。")))]
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(32,3,0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowVRComfort::GetSnapTurn() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowVRComfort::SetSnapTurn(S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("Turning with mouse/keys jumps in steps instead of rotating smoothly. Helps against motion sickness."), TEXT("转向时按固定角度跳跃旋转，有助于减轻晕眩。"), TEXT("轉向時按固定角度跳躍旋轉，有助於減輕暈眩。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Snap turning"), TEXT("分段转向"), TEXT("分段轉向")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(32,3,0,0)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(Loc(TEXT("Snap turn step: %p degrees"), TEXT("分段转向角度：%p 度"), TEXT("分段轉向角度：%p 度")).Replace(TEXT("%p"), *FString::Printf(TEXT("%.0f"), FWowVRComfort::GetSnapTurnDegrees()*1.0f)));}).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(32,3,0,3)
            [SNew(SWowStepSlider)
                .ToolTip(WowTip(Loc(TEXT("How many degrees each turning step is (15-90)."), TEXT("每次分段转向的角度（15-90 度）。"), TEXT("每次分段轉向的角度（15-90 度）。"))))
                .Value_Lambda([](){return (FWowVRComfort::GetSnapTurnDegrees()-15.0f)/(90.0f-15.0f);})
                .OnValueChanged_Lambda([](float V){FWowVRComfort::SetSnapTurnDegrees(15.0f+(90.0f-15.0f)*V);})]
            + SVerticalBox::Slot().AutoHeight().Padding(32,3,0,0)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(FString::Printf(TEXT("%s: %.0f%%"), *Loc(TEXT("Comfort vignette"), TEXT("防晕暗角强度"), TEXT("防暈暗角強度")), FWowVRComfort::GetVignette()*100.0f));}).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(32,3,0,3)
            [SNew(SWowStepSlider)
                .ToolTip(WowTip(Loc(TEXT("Darkens the edge of the view while moving or turning. Higher = stronger. Helps against motion sickness."), TEXT("移动或转向时压暗视野边缘以减轻晕眩。"), TEXT("移動或轉向時壓暗視野邊緣以減輕暈眩。"))))
                .Value_Lambda([](){return (FWowVRComfort::GetVignette()-0.0f)/(1.0f-0.0f);})
                .OnValueChanged_Lambda([](float V){FWowVRComfort::SetVignette(0.0f+(1.0f-0.0f)*V);})]
            + SVerticalBox::Slot().AutoHeight().Padding(32,3,0,0)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(FString::Printf(TEXT("%s: %.2fx"), *Loc(TEXT("Look-down gain"), TEXT("低头视角增益"), TEXT("低頭視角增益")), FWowVRComfort::GetLookDownGain()*1.0f));}).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(32,3,0,3)
            [SNew(SWowStepSlider)
                .ToolTip(WowTip(Loc(TEXT("How much further the view tilts than your head when you look down, so you can see your body and feet while seated (1.0x = like your head)."), TEXT("低头时视野额外下倾的倍率，方便坐姿看到身体与脚部。"), TEXT("低頭時視野額外下傾的倍率，方便坐姿看到身體與腳部。"))))
                .Value_Lambda([](){return (FWowVRComfort::GetLookDownGain()-1.0f)/(3.0f-1.0f);})
                .OnValueChanged_Lambda([](float V){FWowVRComfort::SetLookDownGain(1.0f+(3.0f-1.0f)*V);})]
            + SVerticalBox::Slot().AutoHeight().Padding(32,3,0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowVRComfort::GetLeanOver() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowVRComfort::SetLeanOver(S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("When you look down, the view leans out over your chest so legs and feet come into view."), TEXT("低头时视角略微前倾，更容易看到双腿与双脚。"), TEXT("低頭時視角略微前傾，更容易看到雙腿與雙腳。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Lean over when looking down"), TEXT("低头时视角前倾"), TEXT("低頭時視角前傾")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(32,3,0,0)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(FString::Printf(TEXT("%s: %.2fx"), *Loc(TEXT("Movement acceleration"), TEXT("移动加速度"), TEXT("移動加速度")), FWowVRComfort::GetAcceleration()*1.0f));}).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(32,3,0,3)
            [SNew(SWowStepSlider)
                .ToolTip(WowTip(Loc(TEXT("How quickly you start and stop running. Lower = gentler (more comfortable)."), TEXT("起跑与停止的速度曲线，数值越低越柔和舒适。"), TEXT("起跑與停止的速度曲線，數值越低越柔和舒適。"))))
                .Value_Lambda([](){return (FWowVRComfort::GetAcceleration()-0.5f)/(1.5f-0.5f);})
                .OnValueChanged_Lambda([](float V){FWowVRComfort::SetAcceleration(0.5f+(1.5f-0.5f)*V);})]
            + SVerticalBox::Slot().AutoHeight().Padding(32,3,0,3)
            [SNew(SWowCheckButton).Style(WowCheckStyle())
                .IsChecked_Lambda([](){return FWowVRComfort::GetDepthOfField() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                .OnCheckStateChanged_Lambda([](ECheckBoxState S){FWowVRComfort::SetDepthOfField(S==ECheckBoxState::Checked);})
                .ToolTip(WowTip(Loc(TEXT("Blur things far from what you look at, inside the headset. Needs the general Depth of Field option as well."), TEXT("在 VR 头显内启用景深效果（需同时开启常规景深）。"), TEXT("在 VR 頭戴裝置內啟用景深效果（需同時開啟一般景深）。"))))
                [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Depth of field in the headset"), TEXT("在头显中启用景深"), TEXT("在頭戴裝置中啟用景深")))).Font(OptFont()).ColorAndOpacity(LoginOptionsText)]]
            + SVerticalBox::Slot().AutoHeight().Padding(32,3,0,0)
            [SNew(STextBlock).Font(OptFont()).Text_Lambda([](){return FText::FromString(FString::Printf(TEXT("%s: %.0f%%"), *Loc(TEXT("Head stillness"), TEXT("头部防抖静止度"), TEXT("頭部防抖靜止度")), FWowVRComfort::GetHeadStillness()*100.0f));}).ColorAndOpacity(LoginOptionsText)]
            + SVerticalBox::Slot().AutoHeight().Padding(32,3,0,3)
            [SNew(SWowStepSlider)
                .ToolTip(WowTip(Loc(TEXT("Holds tiny head movements still. 0 % = the view follows your head exactly (recommended). Higher values can feel sticky."), TEXT("过滤微小头部抖动。0% 为完全跟随头部（推荐）。"), TEXT("過濾微小頭部抖動。0% 為完全跟隨頭部（推薦）。"))))
                .Value_Lambda([](){return (FWowVRComfort::GetHeadStillness()-0.0f)/(1.0f-0.0f);})
                .OnValueChanged_Lambda([](float V){FWowVRComfort::SetHeadStillness(0.0f+(1.0f-0.0f)*V);})]
            + SVerticalBox::Slot().AutoHeight().Padding(0,3)
            [MakeOptionButton(Loc(TEXT("Recenter VR view"), TEXT("重置 VR 视角中心"), TEXT("重設 VR 視角中心")), FOnClicked::CreateLambda([](){FWowVRSupport::Recenter(); return FReply::Handled();}), Loc(TEXT("Makes the direction you are looking now straight ahead, and the interface panels move around it."), TEXT("将当前视线方向设为正前方，并重新排列界面面板。"), TEXT("將目前視線方向設為正前方，並重新排列介面面板。")))]
    );
    ExpPages->SetActiveWidgetIndex(FMath::Clamp(GExperimentalTab,0,ExpPages->GetNumWidgets()-1));
    return SNew(SVerticalBox)
      +SVerticalBox::Slot().AutoHeight().Padding(0,14,0,5)
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Experimental"), TEXT("实验功能"), TEXT("實驗功能"))))
                .Font(FWowNativeWidgetStyle::Heading(20)).ColorAndOpacity(LoginOptionsGold)]
      +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,10)
            [SNew(STextBlock).Text(FText::FromString(Loc(TEXT("Features beyond the original client. They may change or be removed; some cost performance."), TEXT("超出原版客户端的扩展实验功能，可能会调整或消耗额外性能。"), TEXT("超出原版客戶端的擴展實驗功能，可能會調整或消耗額外效能。")))).AutoWrapText(true).Font(OptFont(10)).ColorAndOpacity(LoginOptionsText)]
      +SVerticalBox::Slot().FillHeight(1)
      [SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth().Padding(0,0,10,0)
        [SNew(SBox).WidthOverride(150.f)[SNew(SScrollBox).ScrollBarStyle(WowScrollStyle())+SScrollBox::Slot()[ExpCategories]]]
        +SHorizontalBox::Slot().FillWidth(1)
        [ExpPages]];
}

#include "ui/screens/menu_screen.h"

#include <cstdint>
#include <cstdio>
#include <lvgl.h>

#include "app/menu_model.h"
#include "services/geo_utils.h"
#include "ui/icons/aprs_icon_assets.h"
#include "ui/ui_components.h"
#include "ui/ui_styles.h"
#include "ui/menu_card.h"
#include "app/localization.h"

namespace Ui {
namespace MenuScreen {
namespace {

lv_color_t colorFromHex(std::uint32_t value) {
    return lv_color_hex(value);
}

lv_obj_t* rows[App::MenuModel::ITEM_COUNT] = {};
lv_obj_t* statusLabel = nullptr;
lv_obj_t* locatorLabel = nullptr;
lv_obj_t* gpsBox = nullptr;
lv_obj_t* gpsGlyph = nullptr;
lv_obj_t* messageBox = nullptr;
lv_obj_t* messageGlyph = nullptr;
lv_obj_t* messageBadge = nullptr;
lv_obj_t* messageBadgeLabel = nullptr;
lv_obj_t* stationBox = nullptr;
lv_obj_t* stationGlyph = nullptr;
lv_obj_t* stationBadge = nullptr;
lv_obj_t* stationBadgeLabel = nullptr;
lv_obj_t* trackerBox = nullptr;
lv_obj_t* trackerImage = nullptr;
lv_obj_t* trailBox = nullptr;
lv_obj_t* trailGlyph = nullptr;
lv_obj_t* digiBox = nullptr;
lv_obj_t* digiImage = nullptr;
lv_obj_t* igateBox = nullptr;
lv_obj_t* igateImage = nullptr;
lv_obj_t* igateOverlay = nullptr;
std::size_t selection = 0;
std::uint32_t renderedReferenceRevision = 0xFFFFFFFFU;

lv_obj_t* createIndicatorContainer(lv_coord_t x) {
    lv_obj_t* box = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, 30, 30);
    lv_obj_align(box, LV_ALIGN_TOP_LEFT, x, 56);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(box, 8, 0);
    lv_obj_set_style_bg_color(box, colorFromHex(0x17243A), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(box, 1, 0);
    lv_obj_set_style_border_color(box, colorFromHex(0x46566E), 0);
    return box;
}

lv_obj_t* createIndicatorBox(
    lv_coord_t x,
    const char* glyph,
    lv_obj_t*& glyphLabel) {

    lv_obj_t* box = createIndicatorContainer(x);
    glyphLabel = lv_label_create(box);
    lv_label_set_text(glyphLabel, glyph);
    lv_obj_set_style_text_font(glyphLabel, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(glyphLabel, colorFromHex(0x46566E), 0);
    lv_obj_center(glyphLabel);
    return box;
}

lv_obj_t* createAprsIndicatorBox(
    lv_coord_t x,
    const lv_img_dsc_t* descriptor,
    lv_obj_t*& image,
    const char* overlayText = nullptr,
    lv_obj_t** overlay = nullptr) {

    lv_obj_t* box = createIndicatorContainer(x);
    image = lv_img_create(box);
    lv_img_set_src(image, descriptor);
    lv_obj_set_style_img_recolor(image, colorFromHex(0x46566E), 0);
    lv_obj_set_style_img_recolor_opa(image, LV_OPA_COVER, 0);
    lv_obj_center(image);

    if (overlayText != nullptr && overlayText[0] != '\0' && overlay != nullptr) {
        *overlay = lv_label_create(box);
        lv_label_set_text(*overlay, overlayText);
        lv_obj_set_style_text_font(*overlay, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(*overlay, colorFromHex(0x46566E), 0);
        lv_obj_set_style_bg_color(*overlay, colorFromHex(0x101A2B), 0);
        lv_obj_set_style_bg_opa(*overlay, LV_OPA_70, 0);
        lv_obj_set_style_radius(*overlay, 4, 0);
        lv_obj_set_style_pad_left(*overlay, 1, 0);
        lv_obj_set_style_pad_right(*overlay, 1, 0);
        lv_obj_center(*overlay);
    }
    return box;
}

void createBadge(
    lv_obj_t* box,
    lv_obj_t*& badge,
    lv_obj_t*& badgeLabel) {

    badge = lv_obj_create(box);
    lv_obj_remove_style_all(badge);
    lv_obj_set_size(badge, 15, 15);
    lv_obj_align(badge, LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(badge, colorFromHex(0xF05B67), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(badge, 1, 0);
    lv_obj_set_style_border_color(badge, colorFromHex(0x101D31), 0);

    badgeLabel = lv_label_create(badge);
    lv_obj_set_style_text_font(badgeLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(badgeLabel, lv_color_white(), 0);
    lv_obj_center(badgeLabel);
    lv_obj_add_flag(badge, LV_OBJ_FLAG_HIDDEN);
}

void setIndicatorColor(lv_obj_t* box, lv_obj_t* glyph, lv_color_t color) {
    if (box != nullptr) {
        lv_obj_set_style_border_color(box, color, 0);
    }
    if (glyph != nullptr) {
        lv_obj_set_style_text_color(glyph, color, 0);
    }
}

void setAprsIndicatorColor(
    lv_obj_t* box,
    lv_obj_t* image,
    lv_obj_t* overlay,
    lv_color_t color) {

    if (box != nullptr) {
        lv_obj_set_style_border_color(box, color, 0);
    }
    if (image != nullptr) {
        lv_obj_set_style_img_recolor(image, color, 0);
        lv_obj_set_style_img_recolor_opa(image, LV_OPA_COVER, 0);
    }
    if (overlay != nullptr) {
        lv_obj_set_style_text_color(overlay, color, 0);
    }
}

void renderBadge(
    lv_obj_t* badge,
    lv_obj_t* label,
    std::uint8_t count,
    lv_color_t color) {

    if (badge == nullptr || label == nullptr) {
        return;
    }
    if (count == 0U) {
        lv_obj_add_flag(badge, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    char text[2] = {
        static_cast<char>('0' + (count > 9U ? 9U : count)),
        '\0'
    };
    lv_label_set_text(label, text);
    lv_obj_set_style_bg_color(badge, color, 0);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_HIDDEN);
}

void renderIndicators(const IndicatorState& indicators) {
    const lv_color_t inactive = colorFromHex(0x46566E);
    lv_color_t gpsColor = inactive;
    if (indicators.gpsFix) {
        gpsColor = colorFromHex(0x42D392);
    } else if (indicators.gpsReceiverDetected || indicators.gpsNmeaPacket) {
        gpsColor = colorFromHex(0xFFB547);
    } else if (indicators.gpsSerialTraffic) {
        gpsColor = colorFromHex(0xD68B4B);
    }
    setIndicatorColor(gpsBox, gpsGlyph, gpsColor);

    const bool hasUnreadMessages = indicators.unreadMessages > 0U;
    const lv_color_t messageColor = hasUnreadMessages
        ? colorFromHex(0xFFB547)
        : inactive;
    setIndicatorColor(messageBox, messageGlyph, messageColor);
    renderBadge(
        messageBadge,
        messageBadgeLabel,
        indicators.unreadMessages,
        colorFromHex(0xF05B67));

    const bool hasNewStations = indicators.newStations > 0U;
    const lv_color_t stationColor = hasNewStations
        ? colorFromHex(0x56C7FF)
        : inactive;
    setIndicatorColor(stationBox, stationGlyph, stationColor);
    renderBadge(
        stationBadge,
        stationBadgeLabel,
        indicators.newStations,
        colorFromHex(0x2764D8));

    lv_color_t trackerColor = inactive;
    if (indicators.trackerActive) {
        trackerColor = colorFromHex(0x42D392);
    } else if (indicators.trackerConfigured) {
        trackerColor = colorFromHex(0xFFB547);
    }
    setAprsIndicatorColor(trackerBox, trackerImage, nullptr, trackerColor);

    lv_color_t trailColor = inactive;
    if (indicators.trailError) {
        trailColor = colorFromHex(0xF05B67);
    } else if (indicators.trailRecording) {
        trailColor = colorFromHex(0x42D392);
    } else if (indicators.trailPaused || indicators.trailConfigured) {
        trailColor = colorFromHex(0xFFB547);
    }
    setIndicatorColor(trailBox, trailGlyph, trailColor);

    const lv_color_t digiColor = indicators.digiEnabled
        ? colorFromHex(0xB59AFF)
        : inactive;
    setAprsIndicatorColor(digiBox, digiImage, nullptr, digiColor);

    lv_color_t igateColor = inactive;
    if (indicators.igateEnabled) {
        igateColor = indicators.igateVerified
            ? colorFromHex(0x42D392)
            : colorFromHex(0xFFB547);
    }
    setAprsIndicatorColor(igateBox, igateImage, igateOverlay, igateColor);
}

void renderLocator(const Services::PositionReference& reference) {
    if (locatorLabel == nullptr || renderedReferenceRevision == reference.revision) {
        return;
    }
    renderedReferenceRevision = reference.revision;

    char locator[7] = {};
    if (reference.valid && Services::maidenheadLocator(
            reference.latitude,
            reference.longitude,
            locator,
            sizeof(locator))) {
        char text[20];
        std::snprintf(
            text,
            sizeof(text),
            "%s %s",
            reference.fromGps ? "GPS" : "DEF",
            locator);
        lv_label_set_text(locatorLabel, text);
        lv_obj_set_style_text_color(
            locatorLabel,
            reference.fromGps ? colorFromHex(0x42D392) : colorFromHex(0x56C7FF),
            0);
    } else {
        lv_label_set_text(locatorLabel, "LOC ------");
        lv_obj_set_style_text_color(locatorLabel, colorFromHex(0x92A7C7), 0);
    }
}

struct Visual { MenuIcons::Icon icon; std::uint32_t color; const char* cz; const char* en; };
Visual visual(App::ScreenId id) {
    using I=MenuIcons::Icon;using S=App::ScreenId;
    switch(id){
    case S::LoRaStatus:return {I::Radio,0x64D8DA,"Radio, prijem a TX","Radio, RX and TX"};
    case S::Radiosonde:return {I::Balloon,0x8AB9FF,"RS41, FSK a telemetrie","RS41, FSK and telemetry"};
    case S::Paging:return {I::Message,0x93D6FF,"POCSAG / Wi-Fi","POCSAG / Wi-Fi"};
    case S::Sstv:return {I::Map,0x6CE3A4,"Obraz pres FM, 70 cm","FM pictures, 70 cm"};
    case S::RfTh:return {I::Weather,0xFFD18A,"OOK / GPIO, 433.92 MHz","OOK / GPIO, 433.92 MHz"};
    case S::Stations:return {I::Stations,0x8AB9FF,"Stanice a navigace","Stations and navigation"};
    case S::Messages:return {I::Message,0xB59AFF,"Prijem a odesilani","Receive and send"};
    case S::Weather:return {I::Weather,0xFFD18A,"APRS meteorologie","APRS weather"};
    case S::Map:return {I::Map,0x6CE3A4,"Offline mapa z SD","Offline map from SD"};
    case S::Tracker:return {I::Tracker,0x64D8DA,"GPS a SmartBeacon","GPS and SmartBeacon"};
    case S::Beacon:return {I::Beacon,0x64D8DA,"Jednorazove vysilani","One-shot transmission"};
    case S::Trail:return {I::Trail,0x6CE3A4,"Zaznam GPS trasy","GPS track recording"};
    case S::DigiIgate:return {I::Gateway,0xB59AFF,"Digipeater a APRS-IS","Digipeater and APRS-IS"};
    case S::GpsStatus:return {I::Gps,0x6CE3A4,"Poloha a lokator","Position and locator"};
    case S::Compass:return {I::Tracker,0x64D8DA,"Magneticky kurz a kalibrace","Magnetic heading and calibration"};
    case S::Astronomy:return {I::Astronomy,0xFFD18A,"Slunce a Mesic","Sun and Moon"};
    case S::Diagnostics:return {I::Diagnostics,0x64D8DA,"RSSI a stav systemu","RSSI and system status"};
    case S::Power:return {I::Power,0x6CE3A4,"Baterie a nabijeni","Battery and charging"};
    default:return {I::Settings,0xA6BCCB,"Radio, displej a jazyk","Radio, display and language"};
    }
}
void refresh() {
    for(std::size_t index=0;index<App::MenuModel::count();++index)
        MenuCard::select(rows[index],index==selection);
    lv_label_set_text_fmt(statusLabel,"%u/%u",static_cast<unsigned>(selection+1),static_cast<unsigned>(App::MenuModel::count()));
    lv_obj_set_style_text_color(statusLabel,colorFromHex(0x92A7C7),0);
    if(rows[selection])lv_obj_scroll_to_view(rows[selection],LV_ANIM_ON);
}

void rowClicked(lv_event_t* event) {
    if (lv_event_get_code(event) != LV_EVENT_SHORT_CLICKED) return;
    const auto index=static_cast<std::size_t>(
        reinterpret_cast<std::intptr_t>(lv_event_get_user_data(event)));
    if(index>=App::MenuModel::count())return;
    selection=index;
    // The active screen is only replaced after the LVGL callback returns.
    requestNavigation(App::NavigationAction::Confirm);
}

}  // namespace

void create(
    std::size_t selectedIndex,
    const Services::PositionReference& reference,
    const IndicatorState& indicators) {

    selection = selectedIndex % App::MenuModel::count();
    resetScreen();
    createClockHeader();

    gpsBox = createIndicatorBox(12, LV_SYMBOL_GPS, gpsGlyph);
    messageBox = createIndicatorBox(56, LV_SYMBOL_BELL, messageGlyph);
    createBadge(messageBox, messageBadge, messageBadgeLabel);
    stationBox = createIndicatorBox(100, LV_SYMBOL_WIFI, stationGlyph);
    createBadge(stationBox, stationBadge, stationBadgeLabel);
    trackerBox = createAprsIndicatorBox(144, &AprsIconAssets::car, trackerImage);
    trailBox = createIndicatorBox(188, LV_SYMBOL_SAVE, trailGlyph);
    digiBox = createAprsIndicatorBox(232, &AprsIconAssets::digipeater, digiImage);
    igateBox = createAprsIndicatorBox(276, &AprsIconAssets::gateway, igateImage, "L", &igateOverlay);
    renderIndicators(indicators);

    locatorLabel = lv_label_create(lv_scr_act());
    lv_obj_set_size(locatorLabel, 126, 20);
    lv_label_set_long_mode(locatorLabel, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(locatorLabel, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(locatorLabel, &lv_font_montserrat_14, 0);
    lv_obj_align(locatorLabel, LV_ALIGN_BOTTOM_RIGHT, -12, -68);
    renderedReferenceRevision = 0xFFFFFFFFU;
    renderLocator(reference);

    lv_obj_t* content = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(content);
    lv_obj_set_size(content, 306, 300);
    lv_obj_add_flag(content,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(content, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(content, LV_SCROLLBAR_MODE_OFF);
    lv_obj_align(content, LV_ALIGN_TOP_MID, 0, 92);
    lv_obj_set_style_pad_row(content, 6, 0);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    for (std::size_t index = 0; index < App::MenuModel::count(); ++index) {
        const App::MenuModel::MenuItem& item = App::MenuModel::item(index);
        const auto v=visual(item.target);
        rows[index]=MenuCard::create(content,54,item.title,App::Localization::isEnglish()?v.en:v.cz,v.icon,v.color);
        lv_obj_add_event_cb(rows[index],rowClicked,LV_EVENT_SHORT_CLICKED,reinterpret_cast<void*>(static_cast<std::intptr_t>(index)));
    }

    statusLabel = lv_label_create(lv_scr_act());
    lv_obj_set_size(statusLabel, 166, 18);
    lv_label_set_long_mode(statusLabel, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(statusLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(statusLabel, colorFromHex(0x92A7C7), 0);
    lv_obj_align(statusLabel, LV_ALIGN_BOTTOM_LEFT, 12, -69);

    refresh();
}

void update(
    const Services::PositionReference& reference,
    const IndicatorState& indicators) {

    renderLocator(reference);
    renderIndicators(indicators);
}

void setMessage(const char* text) {
    if (statusLabel != nullptr) {
        lv_label_set_text(statusLabel, text != nullptr ? text : "");
        lv_obj_set_style_text_color(statusLabel, colorFromHex(0x42D392), 0);
    }
}

void moveSelection(int direction) {
    const std::size_t count = App::MenuModel::count();
    if (direction < 0) {
        selection = selection == 0 ? count - 1 : selection - 1;
    } else if (direction > 0) {
        selection = (selection + 1) % count;
    }
    refresh();
}

std::size_t selectedIndex() {
    return selection;
}

}  // namespace MenuScreen
}  // namespace Ui

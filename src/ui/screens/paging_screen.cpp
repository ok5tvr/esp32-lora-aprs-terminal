#include "ui/screens/paging_screen.h"

#include <lvgl.h>
#include <cstdio>
#include "app/localization.h"
#include "dapnet_call.h"
#include "services/dapnet_service.h"
#include "services/pocsag_service.h"
#include "ui/ui_components.h"

namespace Ui::PagingScreen {
namespace {

lv_obj_t *rxPanel, *txPanel, *rxTab, *txTab, *keyboard;
lv_obj_t *startLabel, *ricInput, *rxStatus, *stats, *pageTitle, *pageText;
lv_obj_t *login, *password, *recipient, *group, *message, *sendButton, *txStatus;
bool isCompose;
bool invalidRic;
unsigned index;
uint32_t drawnRevision;
Pocsag::DecoderStats drawnStats;
uint32_t drawnDrops;
Dapnet::Status drawnSendStatus;

const char* tr(const char* cs, const char* en) {
    return App::Localization::text(cs, en);
}

lv_obj_t* label(lv_obj_t* parent, int x, int y, int width, const char* text) {
    auto* object = lv_label_create(parent);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_width(object, width);
    lv_obj_set_style_text_font(object, &lv_font_montserrat_14, 0);
    lv_label_set_long_mode(object, LV_LABEL_LONG_WRAP);
    lv_label_set_text(object, text);
    return object;
}

lv_obj_t* button(lv_obj_t* parent, int x, int y, int width, const char* text, lv_event_cb_t action) {
    auto* object = lv_btn_create(parent);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, 34);
    lv_obj_set_style_pad_all(object, 0, 0);
    lv_obj_add_event_cb(object, action, LV_EVENT_SHORT_CLICKED, nullptr);
    auto* caption = lv_label_create(object);
    lv_label_set_text(caption, text);
    lv_obj_center(caption);
    return object;
}

lv_obj_t* panel() {
    auto* object = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(object);
    lv_obj_set_pos(object, 12, 95);
    lv_obj_set_size(object, 296, 332);
    lv_obj_clear_flag(object, LV_OBJ_FLAG_SCROLLABLE);
    return object;
}

void hideKeyboard() {
    lv_keyboard_set_textarea(keyboard, nullptr);
    lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
}

void keyboardDone(lv_event_t*) { hideKeyboard(); }

void showKeyboard(lv_event_t* event) {
    auto* field = lv_event_get_target(event);
    lv_keyboard_set_mode(keyboard, field == ricInput ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_textarea(keyboard, field);
    lv_obj_clear_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(keyboard);
}

lv_obj_t* input(lv_obj_t* parent, int x, int y, int width, int height,
                const char* placeholder, unsigned limit, bool lines = false) {
    auto* object = lv_textarea_create(parent);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, height);
    lv_obj_set_style_pad_all(object, 5, 0);
    lv_obj_set_style_text_font(object, &lv_font_montserrat_14, 0);
    lv_textarea_set_placeholder_text(object, placeholder);
    lv_textarea_set_one_line(object, !lines);
    lv_textarea_set_max_length(object, limit);
    lv_obj_add_event_cb(object, showKeyboard, LV_EVENT_CLICKED, nullptr);
    return object;
}

void tabs(bool compose) {
    hideKeyboard();
    isCompose = compose;
    if (compose) {
        lv_obj_add_flag(rxPanel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(txPanel, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(txPanel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(rxPanel, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_style_bg_color(rxTab, lv_color_hex(compose ? 0x263947 : 0x156B79), 0);
    lv_obj_set_style_bg_color(txTab, lv_color_hex(compose ? 0x156B79 : 0x263947), 0);
}

void rxClick(lv_event_t*) { tabs(false); }
void txClick(lv_event_t*) { tabs(true); }

void filter(lv_event_t*) {
    hideKeyboard();
    const auto* text = lv_textarea_get_text(ricInput);
    uint32_t ric = 0;
    for (const char* c = text; *c; ++c) ric = ric * 10U + (*c - '0');
    invalidRic = ric > Pocsag::MaxRic;
    if (!invalidRic) {
        Pocsag::setFilter(*text != '\0', ric);
        index = 0;
    }
    drawnRevision = UINT32_MAX;
    update();
}

void start(lv_event_t*) { requestNavigation(App::NavigationAction::Confirm); }
void previous(lv_event_t*) { requestNavigation(App::NavigationAction::Up); }
void next(lv_event_t*) { requestNavigation(App::NavigationAction::Down); }

void send(lv_event_t*) {
    hideKeyboard();
    if (Dapnet::submit(lv_textarea_get_text(login), lv_textarea_get_text(password),
                       lv_textarea_get_text(recipient), lv_textarea_get_text(group),
                       lv_textarea_get_text(message))) {
        lv_textarea_set_text(password, "");
    }
    update();
}

const char* rxStatusText(const Pocsag::State& state) {
    if (invalidRic) return tr("RIC musi byt 0 az 2097151.", "RIC must be 0 to 2097151.");
    if (state.active) return tr("Prijem aktivni", "Receiving");
    switch (state.error) {
        case Pocsag::Error::RadioBusy: return tr("Radio je obsazene.", "Radio is busy.");
        case Pocsag::Error::RadioInit: return tr("Chyba inicializace FSK.", "FSK initialization failed.");
        case Pocsag::Error::CaptureInit: return tr("Chyba prijmu na GPIO32.", "GPIO32 capture failed.");
        default: return tr("Prijem zastaven", "Reception stopped");
    }
}

const char* sendStatusText(Dapnet::Status status) {
    switch (status) {
        case Dapnet::Status::InvalidInput:
            return tr("Vyplnte vsechna pole. Zprava nejvyse 80 znaku ASCII.",
                      "Fill in all fields. Message limit: 80 ASCII characters.");
        case Dapnet::Status::Connecting: return tr("Pripojuji Wi-Fi a overuji cas...", "Connecting Wi-Fi and checking time...");
        case Dapnet::Status::MissingWifi: return tr("Nastavte Wi-Fi v DIGI / iGate.", "Configure Wi-Fi in DIGI / iGate.");
        case Dapnet::Status::WifiTimeout: return tr("Pripojeni k Wi-Fi vyprselo.", "Wi-Fi connection timed out.");
        case Dapnet::Status::ClockUnavailable: return tr("Pro HTTPS chybi platny cas.", "HTTPS requires a valid clock.");
        case Dapnet::Status::Sending: return tr("Odesilam do DAPNETu...", "Sending to DAPNET...");
        case Dapnet::Status::Accepted: return tr("DAPNET zpravu prijal.", "DAPNET accepted the message.");
        case Dapnet::Status::Unauthorized: return tr("Prihlaseni nebo opravneni zamitnuto.", "Login or permission denied.");
        case Dapnet::Status::Rejected: return tr("DAPNET pozadavek odmitl.", "DAPNET rejected the request.");
        case Dapnet::Status::NetworkError:
            return tr("HTTPS bez potvrzeni. Doruceni je nejiste.", "No HTTPS confirmation. Delivery is uncertain.");
        case Dapnet::Status::NoMemory: return tr("Nedostatek pameti.", "Insufficient memory.");
        default: return tr("Pouzijte ucet DAPNET a nazev skupiny vysilacu.",
                           "Use your DAPNET account and the transmitter group name.");
    }
}

}  // namespace

void create() {
    resetScreen();
    createHeader("POCSAG / DAPNET");
    auto* root = lv_scr_act();
    rxTab = button(root, 12, 53, 144, tr("Prijem POCSAG", "POCSAG RX"), rxClick);
    txTab = button(root, 164, 53, 144, "DAPNET", txClick);

    rxPanel = panel();
    label(rxPanel, 0, 8, 205, "439.9875 MHz · 1200 Bd");
    startLabel = lv_obj_get_child(button(rxPanel, 200, 0, 96, "", start), 0);
    ricInput = input(rxPanel, 0, 44, 197, 34, tr("RIC (prazdne = vse)", "RIC (blank = all)"), 7);
    lv_textarea_set_accepted_chars(ricInput, "0123456789");
    if (Pocsag::state().filterEnabled) {
        char current[12];
        snprintf(current, sizeof(current), "%lu", static_cast<unsigned long>(Pocsag::state().filterRic));
        lv_textarea_set_text(ricInput, current);
    }
    button(rxPanel, 204, 44, 92, tr("Filtr", "Filter"), filter);
    rxStatus = label(rxPanel, 0, 89, 296, "");
    stats = label(rxPanel, 0, 113, 296, "");
    pageTitle = label(rxPanel, 0, 146, 296, "");
    pageText = label(rxPanel, 0, 175, 296, "");
    button(rxPanel, 0, 286, 144, tr("Novejsi", "Newer"), previous);
    button(rxPanel, 152, 286, 144, tr("Starsi", "Older"), next);

    txPanel = panel();
    label(txPanel, 0, 0, 144, tr("Ucet DAPNET", "DAPNET account"));
    label(txPanel, 152, 0, 144, tr("Heslo", "Password"));
    login = input(txPanel, 0, 20, 144, 30, "ok5...", 32);
    password = input(txPanel, 152, 20, 144, 30, "", 64);
    lv_textarea_set_password_mode(password, true);
    lv_textarea_set_password_show_time(password, 0);
    label(txPanel, 0, 56, 144, tr("Znacka prijemce", "Recipient"));
    label(txPanel, 152, 56, 144, tr("Skupina vysilacu", "TX group"));
    recipient = input(txPanel, 0, 76, 144, 30, "", 32);
    group = input(txPanel, 152, 76, 144, 30, "", 32);
    message = input(txPanel, 0, 114, 296, 58, tr("Zprava (80 znaku ASCII)", "Message (80 ASCII characters)"),
                    Dapnet::MaxText, true);
    sendButton = button(txPanel, 0, 183, 296, tr("Odeslat do DAPNETu", "Send via DAPNET"), send);
    txStatus = label(txPanel, 0, 230, 296, "");

    keyboard = lv_keyboard_create(root);
    lv_obj_set_size(keyboard, 320, 155);
    lv_obj_set_pos(keyboard, 0, 275);
    lv_obj_add_event_cb(keyboard, keyboardDone, LV_EVENT_READY, nullptr);
    lv_obj_add_event_cb(keyboard, keyboardDone, LV_EVENT_CANCEL, nullptr);

    tabs(false);
    index = 0;
    invalidRic = false;
    drawnRevision = UINT32_MAX;
    drawnStats = {};
    drawnDrops = UINT32_MAX;
    drawnSendStatus = static_cast<Dapnet::Status>(-1);
    update();
}

bool back() {
    if (lv_obj_has_flag(keyboard, LV_OBJ_FLAG_HIDDEN)) return false;
    hideKeyboard();
    return true;
}

void navigate(App::NavigationAction action, App::CommandHandler handler, void* context) {
    if (isCompose || !lv_obj_has_flag(keyboard, LV_OBJ_FLAG_HIDDEN)) return;
    if (action == App::NavigationAction::Confirm && handler) {
        handler(App::Command::PocsagToggle, context);
    } else if (action == App::NavigationAction::Up && index > 0) {
        --index;
    } else if (action == App::NavigationAction::Down && index + 1 < Pocsag::state().count) {
        ++index;
    }
    drawnRevision = UINT32_MAX;
    update();
}

void update() {
    const auto& state = Pocsag::state();
    if (drawnRevision != state.revision) {
        drawnRevision = state.revision;
        if (index >= state.count) index = 0;
        lv_label_set_text(startLabel, state.active ? tr("Zastavit", "Stop") : tr("Spustit", "Start"));
        lv_label_set_text(rxStatus, rxStatusText(state));
        if (state.count) {
            const auto& page = state.pages[index];
            lv_label_set_text_fmt(pageTitle, "%u/%u  |  RIC %lu  |  %c%s", index + 1, state.count,
                                  static_cast<unsigned long>(page.ric), 'A' + page.function,
                                  page.truncated ? " ..." : "");
            lv_label_set_text(pageText, page.text[0] ? page.text : tr("Tonova vyzva", "Tone-only page"));
        } else {
            lv_label_set_text(pageTitle, tr("Zadne zpravy", "No pages"));
            lv_label_set_text(pageText, "");
        }
    }
    if (drawnStats.batches != state.stats.batches || drawnStats.corrected != state.stats.corrected ||
        drawnStats.invalid != state.stats.invalid || drawnDrops != state.drops) {
        drawnStats = state.stats;
        drawnDrops = state.drops;
        lv_label_set_text_fmt(stats, "SYNC %lu   BCH+ %lu   ERR %lu   DROP %lu",
                              static_cast<unsigned long>(drawnStats.batches),
                              static_cast<unsigned long>(drawnStats.corrected),
                              static_cast<unsigned long>(drawnStats.invalid),
                              static_cast<unsigned long>(drawnDrops));
    }
    const auto status = Dapnet::status();
    if (drawnSendStatus != status) {
        drawnSendStatus = status;
        const int http = Dapnet::httpStatus();
        if (http) lv_label_set_text_fmt(txStatus, "%s (HTTP %d)", sendStatusText(status), http);
        else lv_label_set_text(txStatus, sendStatusText(status));
        if (Dapnet::pending()) lv_obj_add_state(sendButton, LV_STATE_DISABLED);
        else lv_obj_clear_state(sendButton, LV_STATE_DISABLED);
    }
}

}  // namespace Ui::PagingScreen

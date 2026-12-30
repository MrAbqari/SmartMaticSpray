#include "button.h"

void ButtonHandler::init() {
    // PIN_BUTTON tidak terpasang di hardware ini — skip pinMode
    Serial.println("[Button] ButtonHandler init OK (no button hardware)");
}

void ButtonHandler::check(uint32_t now) {
    // PIN_BUTTON tidak terpasang — tidak ada yang perlu dicek
    (void)now;
}

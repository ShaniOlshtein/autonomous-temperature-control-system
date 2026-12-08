#pragma once
// ADKeyboard input module (owner: display-ui). Buttons only write settings/state through
// config_store, timer and cooking functions; they never drive relays.
// Stage 4 (decisions 49, 58): SW5 short press (released before 1.2 s) = START on release,
// SW5 hold >= 1.2 s = STOP (no START before it). While a program runs SW1-SW4 are ignored.
// Decision 61: an external START/STOP button (START_STOP_BUTTON_PIN) behaves like SW5, with its
// own debounce and state machine; a press of one source never lets the other fire START.
// Decision 66: every debounced press (SW1-SW5, external button) first calls buzzerSilence(). If it
// returns true (a long alarm was sounding) the press is consumed: no navigation, no edit, and the
// SW5/external press is not armed for START; a STOP hold (1.2 s) from that press still fires.
// Accepted navigation/edit presses call displayUiNoteUserActivity() (selection blink while cooking).

// Configures the ADKeyboard pin (pinMode INPUT + 11 dB attenuation on ADKEY_OUT_PIN) and the
// external START/STOP button (INPUT_PULLUP on START_STOP_BUTTON_PIN). Call before sensors init.
void inputInit();

// Reads and debounces the ADKeyboard, prints one "Button state: SWn ADC=v" line per debounced
// change (E10), handles presses, SW5 release/hold and long presses (was updateButtons).
// Also debounces the external button ("Ext button: pressed/released") and handles its START/STOP.
void inputUpdate();

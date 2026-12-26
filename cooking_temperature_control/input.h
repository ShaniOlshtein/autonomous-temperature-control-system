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
// Decisions 69, 72 (software emergency stop, NOT a certified emergency stop): while
// safetyIsEstopLatched() is true, SW5/external presses are not armed for START (an armed START is
// refused at release), SW1-SW4 only log "ignored (STOP latched)", a running long-press edit stops,
// and an SW1 press that began while latched calls safetyEstopRelease() once after a 3 s hold
// (a buzzer-silencing press counts). STOP holds (1.2 s) still call cookingStop().
#include <stdint.h>

// Configures the ADKeyboard pin (pinMode INPUT + 11 dB attenuation on ADKEY_OUT_PIN), the
// external START/STOP button (INPUT_PULLUP on START_STOP_BUTTON_PIN) and the E-stop button
// (INPUT_PULLUP on ESTOP_BUTTON_PIN + FALLING-edge interrupt). Call before sensors init.
void inputInit();

// Loop context only (never from an ISR). Returns true if the E-stop button was pressed since the
// last call (edges within 50 ms of the last accepted edge are ignored); then writes the micros()
// stamp of the first such press to *isrMicros (if not null). Copies and clears the request under
// a dedicated spinlock. A press while already latched returns true again (caller decides).
bool inputTakeEstopRequest(uint32_t* isrMicros);

// Reads and debounces the ADKeyboard, prints one "Button state: SWn ADC=v" line per debounced
// change (E10), handles presses, SW5 release/hold and long presses (was updateButtons).
// Also debounces the external button ("Ext button: pressed/released") and handles its START/STOP.
void inputUpdate();

// Pocket Brain firmware skeleton (Loop 001): proves that the core library
// builds for the target. It drives no display, mounts no card and opens no
// network. Do not upload before the recovery plan is validated.
// SPDX-License-Identifier: MIT
#include <Arduino.h>

#include "pb/note_path.hpp"
#include "pb/para.hpp"

void setup() {
  Serial.begin(115200);
  const pb::PathCheck check = pb::validate_note_path("Inbox/hello.md");
  Serial.printf("Pocket Brain skeleton - core self-check: %s\n", check.ok() ? "ok" : "failed");
}

void loop() { delay(1000); }

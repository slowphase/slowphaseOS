#pragma once
// slowphaseOS first-boot check after a slowboot install (docs/SLOWBOOT.md, section 7).
// The bootloader marks a newly activated image PENDING_VERIFY. slowphaseOS validates it only
// when it is healthy; otherwise a 60 s timer restarts the device and the bootloader rolls back
// to slowboot. Normal boots (image already valid) are untouched.

// Arduino's weak hook: returning true stops the core from validating the image by itself.
extern "C" bool verifyRollbackLater();

void slowphaseTrialBegin();     // early in setup(): start the trial if this image is pending
void slowphaseTrialMenuShown(); // the main menu has been drawn (health condition 1)
bool slowphaseTrialPending();   // still being checked (Firmware screen, Deep Sleep block)
// Rollback test: arms a deliberate failure of the next first-boot check (marker on SD).
bool slowphaseTrialArmTest();

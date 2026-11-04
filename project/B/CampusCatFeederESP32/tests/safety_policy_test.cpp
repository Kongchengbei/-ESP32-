#include <assert.h>
#include <stdint.h>
#include "../src/SafetyPolicy.h"

int main() {
  using namespace SafetyPolicy;
  // millis() is unsigned and must work across the 32-bit wrap point.
  assert(!elapsedAtLeast(0x00000020u, 0xfffffff0u, 100u));
  assert(elapsedAtLeast(0x00000060u, 0xfffffff0u, 100u));
  assert(!configCommandAllowed(true));
  assert(configCommandAllowed(false));
  assert(buttonReleasedForArm(true, true));
  assert(!buttonReleasedForArm(false, true));
  assert(!buttonReleasedForArm(true, false));
  assert(buttonReleaseAction(999, 2000, 1000) == ButtonRelease::STOP);
  assert(buttonReleaseAction(1000, 2000, 1000) == ButtonRelease::IGNORE);
  assert(buttonReleaseAction(1999, 2000, 1000) == ButtonRelease::IGNORE);
  assert(buttonReleaseAction(2000, 2000, 1000) == ButtonRelease::ARM);
  assert(buttonReleaseAction(500, 1500, 600) == ButtonRelease::STOP);
  assert(buttonReleaseAction(1000, 1500, 600) == ButtonRelease::IGNORE);
  assert(buttonReleaseAction(1500, 1500, 600) == ButtonRelease::ARM);
  assert(bowlWeightInSoftwareRange(-20.0f, -20.0f, 1000.0f));
  assert(!bowlWeightInSoftwareRange(-20.1f, -20.0f, 1000.0f));
  assert(!bowlWeightInSoftwareRange(1000.1f, -20.0f, 1000.0f));
  assert(bowlWeightInSoftwareRange(-5.0f, -5.0f, 200.0f));
  assert(!bowlWeightInSoftwareRange(201.0f, -5.0f, 200.0f));
  assert(deliveryDeltaAccepted(1.0f, 1.0f, 30.0f));
  assert(deliveryDeltaAccepted(30.0f, 1.0f, 30.0f));
  assert(!deliveryDeltaAccepted(0.9f, 1.0f, 30.0f));
  assert(!deliveryDeltaAccepted(30.1f, 1.0f, 30.0f));
  assert(deliveryDeltaAccepted(2.5f, 2.0f, 10.0f));
  assert(!deliveryDeltaAccepted(1.9f, 2.0f, 10.0f));
}

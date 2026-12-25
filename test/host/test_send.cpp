// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// When a transfer to the PC ends early (FruitJamSend.h)
#include "unity.h"
#include "FruitJamSend.h"

void setUp(void) {}
void tearDown(void) {}

static void test_goes_and_waits() {
  FjSendWatch w;
  w.begin(3, 1000);
  TEST_ASSERT_EQUAL(FJ_SEND_GO, w.check(3, true, -1, 64, 1000));
  TEST_ASSERT_EQUAL(FJ_SEND_WAIT, w.check(3, true, -1, 0, 1001));
  // A command sent ahead stays for later
  TEST_ASSERT_EQUAL(FJ_SEND_GO, w.check(3, true, 's', 1, 1002));
}

static void test_port_closed() {
  FjSendWatch w;
  w.begin(3, 0);
  // Closed: there is no room either, it must not wait
  TEST_ASSERT_EQUAL(FJ_SEND_GONE, w.check(4, false, -1, 0, 1));
  // The cable: no close was seen
  TEST_ASSERT_EQUAL(FJ_SEND_GONE, w.check(3, false, -1, 0, 1));
  // Closed and opened again between two calls
  TEST_ASSERT_EQUAL(FJ_SEND_GONE, w.check(4, true, -1, 64, 1));
  w.begin(4, 0);
  TEST_ASSERT_EQUAL(FJ_SEND_GO, w.check(4, true, -1, 64, 1));
}

static void test_stop_byte() {
  FjSendWatch w;
  w.begin(0, 0);
  TEST_ASSERT_EQUAL(FJ_SEND_STOP, w.check(0, true, 0x18, 0, 1));
  TEST_ASSERT_EQUAL(FJ_SEND_STOP, w.check(0, true, 0x18, 64, 1));
}

static void test_stuck() {
  FjSendWatch w;
  const uint32_t t = 0xfffff000u; // The clock runs over
  w.begin(0, t);
  TEST_ASSERT_EQUAL(FJ_SEND_WAIT, w.check(0, true, -1, 0, t + 9999));
  TEST_ASSERT_EQUAL(FJ_SEND_GO, w.check(0, true, -1, 1, t + 9999));
  TEST_ASSERT_EQUAL(FJ_SEND_WAIT, w.check(0, true, -1, 0, t + 19998));
  TEST_ASSERT_EQUAL(FJ_SEND_STUCK, w.check(0, true, -1, 0, t + 19999));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_goes_and_waits);
  RUN_TEST(test_port_closed);
  RUN_TEST(test_stop_byte);
  RUN_TEST(test_stuck);
  return UNITY_END();
}

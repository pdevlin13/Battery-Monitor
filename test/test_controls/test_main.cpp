// Host tests for the single-button controls: pio test -e native
#include <unity.h>
#include "controls.h"

void setUp() {}
void tearDown() {}

static const Settings live = defaultSettings();

// ---------------- Screens ----------------
static void test_single_cycles_screens_long_does_nothing() {
  Controls c;
  TEST_ASSERT_EQUAL(0, c.screen());
  c.press(Press::Single, live, 0);
  TEST_ASSERT_EQUAL(1, c.screen());
  for (int i = 0; i < 3; i++) c.press(Press::Single, live, 0);
  TEST_ASSERT_EQUAL(0, c.screen());   // Main, Graph, Stats, Diag, Main
  TEST_ASSERT_EQUAL(Action::None, c.press(Press::Long, live, 0));
  TEST_ASSERT_EQUAL(Mode::Screens, c.mode());
  TEST_ASSERT_EQUAL(0, c.screen());
}

// ---------------- Menu ----------------
static void test_double_opens_menu_and_moves_items() {
  Controls c;
  c.press(Press::Double, live, 0);
  TEST_ASSERT_EQUAL(Mode::Menu, c.mode());
  TEST_ASSERT_EQUAL(menu::BatteryItem, c.item());   // first: the one used in the field
  c.press(Press::Single, live, 0);   // nothing in the menu
  TEST_ASSERT_EQUAL(menu::BatteryItem, c.item());
  c.press(Press::Double, live, 0);
  TEST_ASSERT_EQUAL(menu::Backlight, c.item());
  for (int i = 0; i < menu::COUNT - 1; i++) c.press(Press::Double, live, 0);
  TEST_ASSERT_EQUAL(menu::BatteryItem, c.item());   // wraps
}

static void test_edit_steps_and_long_saves() {
  Controls c;
  c.press(Press::Double, live, 0);
  for (int i = 0; i < menu::Capacity; i++) c.press(Press::Double, live, 0);
  c.press(Press::Long, live, 0);                 // select Capacity
  TEST_ASSERT_EQUAL(Mode::Edit, c.mode());
  TEST_ASSERT_EQUAL_UINT32(2500, c.draft().bat[0].capacityMah);
  c.press(Press::Single, live, 0);
  TEST_ASSERT_EQUAL_UINT32(3000, c.draft().bat[0].capacityMah);
  c.press(Press::Double, live, 0);               // two steps
  TEST_ASSERT_EQUAL_UINT32(5000, c.draft().bat[0].capacityMah);
  TEST_ASSERT_EQUAL(Action::SaveSetting, c.press(Press::Long, live, 0));
  TEST_ASSERT_EQUAL(Mode::Menu, c.mode());
  TEST_ASSERT_EQUAL(menu::Capacity, c.item());   // back on the same item
}

static void test_backlight_edit_previews() {
  Controls c;
  c.press(Press::Double, live, 0);   // menu
  c.press(Press::Double, live, 0);   // Backlight
  c.press(Press::Long, live, 0);
  TEST_ASSERT_EQUAL(Action::PreviewBacklight, c.press(Press::Single, live, 0));
  TEST_ASSERT_EQUAL_UINT8((live.backlightIndex + 1) % 3, c.draft().backlightIndex);
}

static void test_exit_returns_to_screen_menu_was_opened_from() {
  Controls c;
  c.press(Press::Single, live, 0);
  c.press(Press::Single, live, 0);   // Stats
  c.press(Press::Double, live, 0);
  for (int i = 0; i < menu::Exit; i++) c.press(Press::Double, live, 0);
  TEST_ASSERT_EQUAL(Action::MenuClosed, c.press(Press::Long, live, 0));
  TEST_ASSERT_EQUAL(Mode::Screens, c.mode());
  TEST_ASSERT_EQUAL(2, c.screen());
}

// ---------------- Reset ----------------
static void goToReset(Controls& c) {
  c.press(Press::Double, live, 0);
  for (int i = 0; i < menu::Reset; i++) c.press(Press::Double, live, 0);
  TEST_ASSERT_EQUAL(Action::None, c.press(Press::Long, live, 0));
  TEST_ASSERT_EQUAL(Mode::ConfirmReset, c.mode());
}

static void test_reset_needs_second_long_press() {
  Controls c;
  goToReset(c);
  TEST_ASSERT_EQUAL(Action::ResetSession, c.press(Press::Long, live, 0));
  TEST_ASSERT_EQUAL(Mode::Screens, c.mode());
}

static void test_reset_cancelled_by_other_presses() {
  Controls c;
  goToReset(c);
  TEST_ASSERT_EQUAL(Action::None, c.press(Press::Single, live, 0));
  TEST_ASSERT_EQUAL(Mode::Menu, c.mode());
  TEST_ASSERT_EQUAL(menu::Reset, c.item());
  c.press(Press::Long, live, 0);
  TEST_ASSERT_EQUAL(Action::None, c.press(Press::Double, live, 0));
  TEST_ASSERT_EQUAL(Mode::Menu, c.mode());
}

// ---------------- Timeout ----------------
static void test_menu_times_out_to_main() {
  Controls c(10000);
  c.press(Press::Single, live, 0);   // Graph
  c.press(Press::Double, live, 1000);
  TEST_ASSERT_EQUAL(Action::None, c.tick(10999));
  TEST_ASSERT_EQUAL(Action::MenuClosed, c.tick(11000));
  TEST_ASSERT_EQUAL(Mode::Screens, c.mode());
  TEST_ASSERT_EQUAL(0, c.screen());   // Main, not Graph
  TEST_ASSERT_EQUAL(Action::None, c.tick(30000));
}

static void test_edit_times_out_unsaved() {
  Controls c(10000, 30000);
  c.press(Press::Double, live, 0);
  c.press(Press::Long, live, 0);
  c.press(Press::Single, live, 5000);           // presses restart the timer
  TEST_ASSERT_EQUAL(Action::None, c.tick(34999));   // editing: 30 s, not 10
  TEST_ASSERT_EQUAL(Action::MenuClosed, c.tick(35000));   // not SaveSetting
}

static void test_menu_timeout_short_again_after_saving() {
  Controls c(10000, 30000);
  c.press(Press::Double, live, 0);
  c.press(Press::Long, live, 0);                       // edit
  TEST_ASSERT_EQUAL(Action::SaveSetting, c.press(Press::Long, live, 20000));
  TEST_ASSERT_EQUAL(Action::None, c.tick(29999));      // browsing: 10 s
  TEST_ASSERT_EQUAL(Action::MenuClosed, c.tick(30000));
}

// The loop reads the time, then handles the button: the press can be stamped
// a millisecond after the `now` that tick() gets. Found at bring-up: the
// menu closed as soon as it opened.
static void test_press_after_now_does_not_time_out() {
  Controls c(10000, 30000);
  c.press(Press::Double, live, 5001);            // menu, stamped 5001
  TEST_ASSERT_EQUAL(Action::None, c.tick(5000)); // loop's now was 5000
  TEST_ASSERT_EQUAL(Mode::Menu, c.mode());
  c.press(Press::Long, live, 6002);              // edit
  TEST_ASSERT_EQUAL(Action::None, c.tick(6000));
  TEST_ASSERT_EQUAL(Mode::Edit, c.mode());
}

static void test_screens_never_time_out() {
  Controls c(10000);
  c.press(Press::Single, live, 0);
  TEST_ASSERT_EQUAL(Action::None, c.tick(100000));
  TEST_ASSERT_EQUAL(1, c.screen());
}

// ---------------- Power-up prompt ----------------
static void test_prompt_default_new_on_timeout() {
  Controls c;
  c.startPrompt(false, 0, 5000);
  c.press(Press::Single, live, 1000);   // a single press does nothing
  TEST_ASSERT_EQUAL(Mode::Prompt, c.mode());
  TEST_ASSERT_EQUAL(0, c.screen());
  TEST_ASSERT_EQUAL_UINT32(3000, c.promptLeftMs(2000));
  TEST_ASSERT_EQUAL(Action::None, c.tick(4999));
  TEST_ASSERT_EQUAL(Action::NewSession, c.tick(5000));
  TEST_ASSERT_EQUAL(Mode::Screens, c.mode());
}

static void test_prompt_double_switches_long_confirms() {
  Controls c;
  c.startPrompt(false, 0, 5000);
  c.press(Press::Double, live, 100);
  TEST_ASSERT_TRUE(c.promptResume());
  c.press(Press::Double, live, 200);
  TEST_ASSERT_FALSE(c.promptResume());
  c.press(Press::Double, live, 300);
  TEST_ASSERT_EQUAL(Action::ResumeSession, c.press(Press::Long, live, 400));
  TEST_ASSERT_EQUAL(Action::None, c.tick(6000));   // already answered
}

static void test_prompt_after_flat_cell_defaults_resume() {
  Controls c;
  c.startPrompt(true, 0, 5000);
  c.press(Press::Single, live, 100);   // checking the cell: no effect
  TEST_ASSERT_EQUAL(Action::ResumeSession, c.tick(5000));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_single_cycles_screens_long_does_nothing);
  RUN_TEST(test_double_opens_menu_and_moves_items);
  RUN_TEST(test_edit_steps_and_long_saves);
  RUN_TEST(test_backlight_edit_previews);
  RUN_TEST(test_exit_returns_to_screen_menu_was_opened_from);
  RUN_TEST(test_reset_needs_second_long_press);
  RUN_TEST(test_reset_cancelled_by_other_presses);
  RUN_TEST(test_menu_times_out_to_main);
  RUN_TEST(test_edit_times_out_unsaved);
  RUN_TEST(test_menu_timeout_short_again_after_saving);
  RUN_TEST(test_press_after_now_does_not_time_out);
  RUN_TEST(test_screens_never_time_out);
  RUN_TEST(test_prompt_default_new_on_timeout);
  RUN_TEST(test_prompt_double_switches_long_confirms);
  RUN_TEST(test_prompt_after_flat_cell_defaults_resume);
  return UNITY_END();
}

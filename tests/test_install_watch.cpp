// ARMOR-NODE-HMI host tests - what the screen says while a firmware is installed, and when it looks for a newer one.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <string>

#include "../core/install_watch.hpp"
#include "../core/screen_text.hpp"
#include "check.hpp"

using namespace armor::hmi;

static void test_percent_and_reasons() {
  CHECK(install_percent(0, 0) == -1);
  CHECK(install_percent(5, 0) == -1);
  CHECK(install_percent(0, 200) == 0);
  CHECK(install_percent(199, 200) == 99);
  CHECK(install_percent(200, 200) == 100);
  CHECK(install_percent(300, 200) == 100);
  const struct { const char* error; const char* key; } cases[] = {
      {"connect_failed", "ota_why_download"}, {"read_error", "ota_why_download"}, {"short_read", "ota_why_download"}, {"upload_stalled", "ota_why_download"}, {"http_404", "ota_why_download"},
      {"fetch_signature", "ota_why_download"}, {"checksum_mismatch", "ota_why_refused"}, {"image_invalid", "ota_why_refused"}, {"not_firmware", "ota_why_refused"}, {"bad_signature", "ota_why_refused"},
      {"wrong_firmware", "ota_why_refused"}, {"version_mismatch", "ota_why_refused"}, {"up_to_date", "ota_why_not_newer"}, {"not_newer", "ota_why_not_newer"}, {"no_asset", "ota_why_no_file"},
      {"no_checksum", "ota_why_no_file"}, {"no_memory", "ota_why_write"}, {"no_task", "ota_why_write"}, {"no_partition", "ota_why_write"}, {"bad_size", "ota_why_write"}, {"ota_begin", "ota_why_write"},
      {"ota_write", "ota_why_write"}, {"ota_boot", "ota_why_write"}, {"image_too_big_for_slot", "ota_why_too_big"}, {"something_new", "ota_why_other"}, {"", "ota_why_other"}};
  for (const auto& item : cases) {
    CHECK(std::string(install_reason_key(item.error)) == item.key);
    CHECK(armor::screen::text("en", item.key) != item.key);   // every reason has its words
  }
}

static void test_a_good_install() {
  InstallWatch watch;
  CHECK(watch.update("idle", 0, 0, 0).phase == InstallPhase::kHidden);
  CHECK(watch.update("downloading", 0, 0, 1000).percent == -1);
  InstallShown shown = watch.update("downloading", 50, 100, 2000);
  CHECK(shown.phase == InstallPhase::kDownload && shown.percent == 50 && !shown.restart);
  shown = watch.update("verifying", 100, 100, 3000);
  CHECK(shown.phase == InstallPhase::kVerify && shown.percent == 100);
  shown = watch.update("done", 100, 100, 4000);
  CHECK(shown.phase == InstallPhase::kDone && shown.percent == 100 && !shown.restart);
  CHECK(watch.update("done", 100, 100, 500000).phase == InstallPhase::kDone);   // it stays until the restart
}

static void test_a_stalled_install() {
  InstallWatch watch;
  CHECK(watch.update("downloading", 10, 100, 0).phase == InstallPhase::kDownload);
  CHECK(watch.update("downloading", 10, 100, kInstallStallMs - 1).phase == InstallPhase::kDownload);
  CHECK(watch.update("downloading", 11, 100, kInstallStallMs).phase == InstallPhase::kDownload);   // it moved
  InstallShown shown = watch.update("downloading", 11, 100, 2 * kInstallStallMs);
  CHECK(shown.phase == InstallPhase::kStalled && !shown.restart);
  CHECK(!watch.update("downloading", 12, 100, 2 * kInstallStallMs + kInstallReasonMs - 1).restart);   // given up stays given up
  shown = watch.update("failed", 12, 100, 2 * kInstallStallMs + kInstallReasonMs);
  CHECK(shown.phase == InstallPhase::kStalled && shown.restart);
  CHECK(!watch.update("idle", 0, 0, 3 * kInstallStallMs).restart);   // asked once
}

static void test_a_failed_install() {
  InstallWatch watch;
  CHECK(watch.update("failed", 0, 0, 0).phase == InstallPhase::kHidden);   // an old failure nobody saw run is not said
  watch.started(100);
  CHECK(watch.update("failed", 0, 0, 600).phase == InstallPhase::kFailed);
  CHECK(watch.update("failed", 0, 0, 600 + kInstallReasonMs - 1).phase == InstallPhase::kFailed);
  CHECK(watch.update("failed", 0, 0, 600 + kInstallReasonMs).phase == InstallPhase::kHidden);
  CHECK(watch.update("failed", 0, 0, 600 + kInstallReasonMs + 500).phase == InstallPhase::kHidden);
}

static void test_the_daily_look() {
  UpdateLook look;
  CHECK(!look.due(false, true, 0));
  CHECK(!look.due(true, false, 0));
  CHECK(!look.due(true, true, 1000));   // the clock starts with the address
  CHECK(!look.due(true, true, 1000 + kLookFirstMs - 1));
  CHECK(look.due(true, true, 1000 + kLookFirstMs));
  CHECK(look.asking() && !look.due(true, true, 1000 + kLookFirstMs + 500));
  look.answered(true, 200000);
  CHECK(!look.asking() && !look.due(true, true, 200000 + kLookEveryMs - 1));
  CHECK(look.due(true, true, 200000 + kLookEveryMs));
  look.answered(false, 90000000);
  CHECK(look.due(true, true, 90000000 + kLookRetryMs));
  look.not_started(95000000);
  CHECK(!look.due(true, true, 95000000));
  look.answered(true, 1);   // nothing was asked: ignored
  CHECK(look.due(true, true, 95000000 + kLookRetryMs));
  CHECK(!look.due(false, true, 99000000) && !look.asking());   // switched off: forgotten
}

int main() {
  test_percent_and_reasons();
  test_a_good_install();
  test_a_stalled_install();
  test_a_failed_install();
  test_the_daily_look();
  FINISH("install_watch");
}

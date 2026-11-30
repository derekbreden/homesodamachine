#include <unity.h>
#include <stdint.h>
#include <string.h>

#include "../../src_appliance/settings_core.h"
#include "../../src_appliance/settings_core.cpp"

using namespace stamped_settings;

void setUp() {}
void tearDown() {}

namespace {

struct FakeDisk {
    uint32_t epoch = 0;
    StoredSettings saved{};
    uint8_t unit = TEMP_UNIT_FAHRENHEIT;
    char fname[2][FLAVOR_NAME_MAX + 1] = {{}, {}};
    uint8_t autoUpdate = 0;
    bool failEpoch = false;
    bool failValues = false;
    FakeDisk() { copyStoredSettings(defaults(), saved); }
};

bool writeEpoch(uint32_t epoch, void *ctx) {
    auto &d = *static_cast<FakeDisk *>(ctx);
    if (d.failEpoch) return false;
    d.epoch = epoch;
    return true;
}

bool writeValues(const Image &image, void *ctx) {
    auto &d = *static_cast<FakeDisk *>(ctx);
    if (d.failValues) return false;
    copyStoredSettings(image, d.saved);
    d.unit = image.values[kTemperatureField].bytes[0];
    for (uint8_t ch = 0; ch < 2; ++ch) {
        const Value &v = image.values[kFlavorNameField0 + ch];
        if (v.length) memcpy(d.fname[ch], v.bytes, v.length);
        d.fname[ch][v.length] = '\0';
    }
    d.autoUpdate = image.values[kAutoUpdateField].bytes[0];
    return true;
}

Authority bootDisk(FakeDisk &d) {
    Authority a;
    Image img = defaults();
    copyStoredSettings(d.saved, img);
    restoreTemperatureUnit(img, d.unit);
    restoreFlavorName(img, 0, d.fname[0], strlen(d.fname[0]));
    restoreFlavorName(img, 1, d.fname[1], strlen(d.fname[1]));
    restoreAutoUpdate(img, d.autoUpdate);
    a.begin(img, reserveBootEpoch(d.epoch, writeEpoch, &d));
    return a;
}

void test_layout_and_defaults_preserve_stored_settings_size() {
    TEST_ASSERT_EQUAL_UINT(188u, sizeof(StoredSettings));
    TEST_ASSERT_EQUAL_UINT8(7, kStoredFields);
    TEST_ASSERT_EQUAL_UINT8(11, kFields);
    TEST_ASSERT_EQUAL_INT(7, index(SETTING_TEMPERATURE_UNIT, SETTING_GLOBAL));
    TEST_ASSERT_EQUAL_INT(8, index(SETTING_FLAVOR_NAME, 0));
    TEST_ASSERT_EQUAL_INT(9, index(SETTING_FLAVOR_NAME, 1));
    TEST_ASSERT_EQUAL_INT(10, index(SETTING_AUTO_UPDATE, SETTING_GLOBAL));
    TEST_ASSERT_EQUAL_INT(-1, index(SETTING_FLAVOR_NAME, 2));
    TEST_ASSERT_EQUAL_INT(-1, index(SETTING_FLAVOR_NAME, SETTING_GLOBAL));
    TEST_ASSERT_EQUAL_INT(-1, index(SETTING_AUTO_UPDATE, 0));

    for (uint8_t i = 0; i < kFields; ++i) {
        uint8_t k = 0xFF, ch = 0xFF;
        key(i, k, ch);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(i), index(k, ch));
    }

    const Image def = defaults();
    TEST_ASSERT_TRUE(validImage(def));
    TEST_ASSERT_EQUAL_UINT8(0, def.values[kFlavorNameField0].length);
    TEST_ASSERT_EQUAL_UINT8(0, def.values[kFlavorNameField1].length);
    TEST_ASSERT_EQUAL_UINT8(1, def.values[kAutoUpdateField].length);
    TEST_ASSERT_EQUAL_UINT8(0, def.values[kAutoUpdateField].bytes[0]);
}

void test_valid_value_rules_for_flavor_name_and_auto_update() {
    // Blank flavor name is valid.
    TEST_ASSERT_TRUE(validValue(SETTING_FLAVOR_NAME, nullptr, 0));
    const uint8_t ascii[] = {'D', 'i', 'e', 't', ' ', 'D', 'e', 'w'};
    TEST_ASSERT_TRUE(validValue(SETTING_FLAVOR_NAME, ascii, sizeof(ascii)));

    // 20-byte UTF-8 name is valid; 21 bytes is rejected.
    uint8_t twenty[FLAVOR_NAME_MAX];
    memset(twenty, 'A', sizeof(twenty));
    TEST_ASSERT_TRUE(validValue(SETTING_FLAVOR_NAME, twenty, FLAVOR_NAME_MAX));
    TEST_ASSERT_FALSE(validValue(SETTING_FLAVOR_NAME, twenty, FLAVOR_NAME_MAX + 1));

    // Valid multibyte UTF-8 accepted; truncated UTF-8 or embedded NUL rejected.
    const uint8_t validUtf8[] = {'C', 'a', 'f', 0xC3, 0xA9};
    TEST_ASSERT_TRUE(validValue(SETTING_FLAVOR_NAME, validUtf8, sizeof(validUtf8)));
    const uint8_t badUtf8[] = {0xE2, 0x82};
    TEST_ASSERT_FALSE(validValue(SETTING_FLAVOR_NAME, badUtf8, sizeof(badUtf8)));
    const uint8_t nulByte[] = {'A', 0, 'B'};
    TEST_ASSERT_FALSE(validValue(SETTING_FLAVOR_NAME, nulByte, sizeof(nulByte)));

    // Auto-update accepts 0 or 1 only, 1 byte only.
    const uint8_t off = 0, on = 1, bad = 2;
    TEST_ASSERT_TRUE(validValue(SETTING_AUTO_UPDATE, &off, 1));
    TEST_ASSERT_TRUE(validValue(SETTING_AUTO_UPDATE, &on, 1));
    TEST_ASSERT_FALSE(validValue(SETTING_AUTO_UPDATE, &bad, 1));
    TEST_ASSERT_FALSE(validValue(SETTING_AUTO_UPDATE, &on, 0));
    const uint8_t twoBytes[2] = {1, 0};
    TEST_ASSERT_FALSE(validValue(SETTING_AUTO_UPDATE, twoBytes, 2));
}

void test_flavor_name_and_auto_update_cas_persistence_and_rollback_safety() {
    FakeDisk disk;
    Authority a = bootDisk(disk);
    TEST_ASSERT_TRUE(a.ready());

    // Set ch 0 flavor name via CAS, leaving ch 1 untouched.
    const auto base0 = a.snapshot(SETTING_FLAVOR_NAME, 0);
    const auto base1 = a.snapshot(SETTING_FLAVOR_NAME, 1);
    TEST_ASSERT_EQUAL_UINT8(0, base0.value.length);
    TEST_ASSERT_EQUAL_UINT8(0, base1.value.length);

    const uint8_t cola[] = {'D', 'i', 'e', 't', ' ', 'C', 'o', 'l', 'a'};
    TEST_ASSERT_EQUAL_UINT8(
        SETTING_OK,
        a.compareSet(SETTING_FLAVOR_NAME, 0, base0.revision, cola, sizeof(cola)));
    const auto after0 = a.snapshot(SETTING_FLAVOR_NAME, 0);
    TEST_ASSERT_EQUAL_UINT8(sizeof(cola), after0.value.length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(cola, after0.value.bytes, sizeof(cola));
    TEST_ASSERT_NOT_EQUAL(base0.revision, after0.revision);
    TEST_ASSERT_EQUAL_UINT64(base1.revision, a.snapshot(SETTING_FLAVOR_NAME, 1).revision);

    // Clearing flavor name back to blank "" succeeds and advances stamp.
    const uint8_t lime[] = {'L', 'i', 'm', 'e'};
    TEST_ASSERT_EQUAL_UINT8(
        SETTING_OK,
        a.compareSet(SETTING_FLAVOR_NAME, 1, base1.revision, lime, sizeof(lime)));
    TEST_ASSERT_EQUAL_UINT8(
        SETTING_OK,
        a.compareSet(SETTING_FLAVOR_NAME, 0, after0.revision, nullptr, 0));
    TEST_ASSERT_EQUAL_UINT8(0, a.snapshot(SETTING_FLAVOR_NAME, 0).value.length);

    // Set ch 0 again and enable auto-update, then flush and reboot.
    const auto base0Cleared = a.snapshot(SETTING_FLAVOR_NAME, 0);
    const uint8_t dew[] = {'M', 't', 'n', ' ', 'D', 'e', 'w'};
    TEST_ASSERT_EQUAL_UINT8(
        SETTING_OK,
        a.compareSet(SETTING_FLAVOR_NAME, 0, base0Cleared.revision, dew, sizeof(dew)));
    const auto autoBase = a.snapshot(SETTING_AUTO_UPDATE, SETTING_GLOBAL);
    TEST_ASSERT_EQUAL_UINT8(0, autoBase.value.bytes[0]);
    const uint8_t on = 1;
    TEST_ASSERT_EQUAL_UINT8(
        SETTING_OK,
        a.compareSet(SETTING_AUTO_UPDATE, SETTING_GLOBAL, autoBase.revision, &on, 1));
    TEST_ASSERT_EQUAL_UINT8(1, a.snapshot(SETTING_AUTO_UPDATE, SETTING_GLOBAL).value.bytes[0]);

    // Stale CAS conflicts.
    TEST_ASSERT_EQUAL_UINT8(
        SETTING_CONFLICT,
        a.compareSet(SETTING_AUTO_UPDATE, SETTING_GLOBAL, autoBase.revision, &on, 1));

    TEST_ASSERT_TRUE(a.flush(writeValues, &disk));
    TEST_ASSERT_EQUAL_STRING("Mtn Dew", disk.fname[0]);
    TEST_ASSERT_EQUAL_STRING("Lime", disk.fname[1]);
    TEST_ASSERT_EQUAL_UINT8(1, disk.autoUpdate);

    // Reboot preserves all fields with fresh boot epoch.
    Authority rebooted = bootDisk(disk);
    TEST_ASSERT_TRUE(rebooted.ready());
    TEST_ASSERT_EQUAL_UINT32(2, disk.epoch);
    const auto r0 = rebooted.snapshot(SETTING_FLAVOR_NAME, 0);
    const auto r1 = rebooted.snapshot(SETTING_FLAVOR_NAME, 1);
    const auto ra = rebooted.snapshot(SETTING_AUTO_UPDATE, SETTING_GLOBAL);
    TEST_ASSERT_EQUAL_UINT8(sizeof(dew), r0.value.length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(dew, r0.value.bytes, sizeof(dew));
    TEST_ASSERT_EQUAL_UINT8(sizeof(lime), r1.value.length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(lime, r1.value.bytes, sizeof(lime));
    TEST_ASSERT_EQUAL_UINT8(1, ra.value.bytes[0]);
    TEST_ASSERT_NOT_EQUAL(autoBase.revision, ra.revision);

    // Damaged NVS keys recover cleanly without corrupting stored fields.
    Image damaged = defaults();
    const char brokenUtf8[] = {'O', 'K', '\xE2', '\x82'};
    restoreFlavorName(damaged, 0, brokenUtf8, sizeof(brokenUtf8));
    TEST_ASSERT_EQUAL_UINT8(2, damaged.values[kFlavorNameField0].length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("OK", damaged.values[kFlavorNameField0].bytes, 2);
    restoreAutoUpdate(damaged, 0xFF);
    TEST_ASSERT_EQUAL_UINT8(0, damaged.values[kAutoUpdateField].bytes[0]);
    TEST_ASSERT_TRUE(validImage(damaged));
}

void test_reset_to_defaults_advances_epoch_and_clears_user_values() {
    FakeDisk disk;
    Authority a = bootDisk(disk);
    const uint8_t on = 1;
    const uint8_t dew[] = {'D', 'e', 'w'};
    const Mutation changes[] = {
        {SETTING_FLAVOR_NAME, 0, sizeof(dew), dew},
        {SETTING_AUTO_UPDATE, SETTING_GLOBAL, 1, &on},
    };
    TEST_ASSERT_EQUAL_UINT8(SETTING_OK, a.set(changes, 2));
    const auto beforeReset = a.snapshot(SETTING_AUTO_UPDATE, SETTING_GLOBAL);

    const uint32_t nextEpoch = reserveBootEpoch(disk.epoch, writeEpoch, &disk);
    TEST_ASSERT_EQUAL_UINT32(2, nextEpoch);
    TEST_ASSERT_TRUE(a.resetToDefaults(nextEpoch));
    TEST_ASSERT_TRUE(a.ready());
    TEST_ASSERT_FALSE(a.dirty());
    TEST_ASSERT_EQUAL_UINT8(0, a.snapshot(SETTING_FLAVOR_NAME, 0).value.length);
    TEST_ASSERT_EQUAL_UINT8(0, a.snapshot(SETTING_AUTO_UPDATE, SETTING_GLOBAL).value.bytes[0]);
    TEST_ASSERT_NOT_EQUAL(beforeReset.revision,
                          a.snapshot(SETTING_AUTO_UPDATE, SETTING_GLOBAL).revision);
    TEST_ASSERT_EQUAL_UINT8(
        SETTING_CONFLICT,
        a.compareSet(SETTING_AUTO_UPDATE, SETTING_GLOBAL, beforeReset.revision, &on, 1));
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_layout_and_defaults_preserve_stored_settings_size);
    RUN_TEST(test_valid_value_rules_for_flavor_name_and_auto_update);
    RUN_TEST(test_flavor_name_and_auto_update_cas_persistence_and_rollback_safety);
    RUN_TEST(test_reset_to_defaults_advances_epoch_and_clears_user_values);
    return UNITY_END();
}

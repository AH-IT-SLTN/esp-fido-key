#include "vault.h"

#include <string.h>
#include "crypto.h"

#define CFG_WANT_DATA
#include "macros_config.h"

// Layout of the derived key material: [0..31] ChaCha20 key, [32..63] HMAC key
#define KEY_LEN 64

#if CFG_ENCRYPTED
static uint8_t s_plain[CFG_BLOB_SIZE];
static bool s_unlocked;
#endif

bool vault_encrypted(void) { return CFG_ENCRYPTED; }

#if CFG_ENCRYPTED
bool vault_unlocked(void) { return s_unlocked; }

bool vault_unlock(const char *pin, void (*progress)(void)) {
    uint8_t key[KEY_LEN], tag[32];
    pbkdf2_hmac_sha256((const uint8_t *)pin, strlen(pin), cfg_salt, sizeof cfg_salt,
                       CFG_KDF_ITERATIONS, key, sizeof key, progress);

    // tag = HMAC(mac_key, salt || nonce || ciphertext)
    const uint8_t *parts[3] = {cfg_salt, cfg_nonce, cfg_blob};
    const size_t lens[3] = {sizeof cfg_salt, sizeof cfg_nonce, CFG_BLOB_SIZE};
    hmac_sha256_parts(key + 32, 32, parts, lens, 3, tag);

    bool ok = ct_equal(tag, cfg_tag, sizeof tag);
    if (ok) {
        memcpy(s_plain, cfg_blob, CFG_BLOB_SIZE);
        chacha20_xor(key, cfg_nonce, 1, s_plain, CFG_BLOB_SIZE);
        s_unlocked = true;
    }
    secure_zero(key, sizeof key);
    secure_zero(tag, sizeof tag);
    return ok;
}

void vault_lock(void) {
    secure_zero(s_plain, sizeof s_plain);
    s_unlocked = false;
}

static const char *str(uint32_t off) {
    if (!s_unlocked || off >= CFG_BLOB_SIZE) return "";
    return (const char *)&s_plain[off];
}
#else
bool vault_unlocked(void) { return true; }
bool vault_unlock(const char *pin, void (*progress)(void)) { return true; }
void vault_lock(void) {}

static const char *str(uint32_t off) {
    return off < CFG_BLOB_SIZE ? (const char *)&cfg_blob[off] : "";
}
#endif

int vault_subject_count(void) { return CFG_SUBJECT_COUNT; }

static bool valid(int s) { return s >= 0 && s < CFG_SUBJECT_COUNT; }

const char *vault_subject_name(int s) { return valid(s) ? str(cfg_subjects[s].name) : ""; }
uint16_t    vault_subject_color(int s) { return valid(s) ? cfg_subjects[s].color : 0; }
int         vault_entry_count(int s) { return valid(s) ? cfg_subjects[s].count : 0; }

const char *vault_entry_label(int s, int e) {
    if (!valid(s) || e < 0 || e >= cfg_subjects[s].count) return "";
    return str(cfg_entries[cfg_subjects[s].first + e].label);
}

const char *vault_entry_text(int s, int e) {
    if (!valid(s) || e < 0 || e >= cfg_subjects[s].count) return "";
    return str(cfg_entries[cfg_subjects[s].first + e].text);
}

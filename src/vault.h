#pragma once
#include <stdbool.h>
#include <stdint.h>

// Access to the configured subjects/entries. When a PIN is configured the
// strings are encrypted in flash and only readable after vault_unlock().
// While locked, every string accessor returns "".

bool vault_encrypted(void);
bool vault_unlocked(void);
// Derive the key from the PIN and decrypt (takes ~1 s). `progress` is called
// periodically during key derivation. Returns false for a wrong PIN.
bool vault_unlock(const char *pin, void (*progress)(void));
void vault_lock(void);   // wipes decrypted data from RAM

int         vault_subject_count(void);
const char *vault_subject_name(int s);
uint16_t    vault_subject_color(int s);
int         vault_entry_count(int s);
const char *vault_entry_label(int s, int e);
const char *vault_entry_text(int s, int e);

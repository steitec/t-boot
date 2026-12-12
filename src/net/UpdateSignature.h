#pragma once
#include <UpdateInfo.h>

// true if the description was signed with the private key that belongs to include/update_key.h.
bool updateSignatureValid(const updateinfo::Info& info);

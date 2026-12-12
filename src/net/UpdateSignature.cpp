#include "UpdateSignature.h"

#include <mbedtls/base64.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include "update_key.h"

// The key is stored as base64 of its DER form (SubjectPublicKeyInfo), without the PEM lines.
bool updateSignatureValid(const updateinfo::Info& info) {
    static const char key[] = TBOOT_UPDATE_KEY;
    uint8_t der[128], sig[96], hash[32];
    size_t derLen = 0, sigLen = 0;
    if (sizeof(key) < 2 ||
        mbedtls_base64_decode(der, sizeof(der), &derLen, reinterpret_cast<const uint8_t*>(key), sizeof(key) - 1) != 0 ||
        mbedtls_base64_decode(sig, sizeof(sig), &sigLen, reinterpret_cast<const uint8_t*>(info.signature.data()),
                              info.signature.size()) != 0)
        return false;
    const std::string text = updateinfo::signedText(info);
    if (mbedtls_sha256_ret(reinterpret_cast<const uint8_t*>(text.data()), text.size(), hash, 0) != 0) return false;
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    const bool ok = mbedtls_pk_parse_public_key(&pk, der, derLen) == 0 && mbedtls_pk_can_do(&pk, MBEDTLS_PK_ECDSA) &&
                    mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, hash, sizeof(hash), sig, sigLen) == 0;
    mbedtls_pk_free(&pk);
    return ok;
}

#ifndef MBEDTLS_CONFIG_H
#define MBEDTLS_CONFIG_H

/* ── System support ──────────────────────────────────────────────────────── */
#define MBEDTLS_HAVE_ASM
#define MBEDTLS_PLATFORM_C
#define MBEDTLS_PLATFORM_MEMORY
#define MBEDTLS_NO_PLATFORM_ENTROPY

/* ── Hash ────────────────────────────────────────────────────────────────── */
#define MBEDTLS_SHA256_C
#define MBEDTLS_SHA512_C          /* needed for SHA-384 ciphersuites          */
#define MBEDTLS_MD_C
#define MBEDTLS_MD5_C             /* needed by X.509 cert parsing             */

/* ── Symmetric crypto ────────────────────────────────────────────────────── */
#define MBEDTLS_AES_C
#define MBEDTLS_CIPHER_C
#define MBEDTLS_CIPHER_MODE_CBC
#define MBEDTLS_GCM_C

/* ── Asymmetric crypto ───────────────────────────────────────────────────── */
#define MBEDTLS_BIGNUM_C
#define MBEDTLS_RSA_C
#define MBEDTLS_PKCS1_V15
#define MBEDTLS_PKCS1_V21

/* ── ECC (required by every major server for ECDHE) ─────────────────────── */
#define MBEDTLS_ECP_C
#define MBEDTLS_ECDH_C
#define MBEDTLS_ECDSA_C
#define MBEDTLS_ECP_DP_SECP192R1_ENABLED
#define MBEDTLS_ECP_DP_SECP224R1_ENABLED
#define MBEDTLS_ECP_DP_SECP256R1_ENABLED   /* P-256  — universally supported  */
#define MBEDTLS_ECP_DP_SECP384R1_ENABLED   /* P-384                           */
#define MBEDTLS_ECP_DP_SECP521R1_ENABLED

/* ── Key exchange modes ──────────────────────────────────────────────────── */
#define MBEDTLS_KEY_EXCHANGE_RSA_ENABLED
#define MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED    /* required by Google/GitHub */
#define MBEDTLS_KEY_EXCHANGE_ECDHE_ECDSA_ENABLED  /* required by Cloudflare    */

/* ── TLS ─────────────────────────────────────────────────────────────────── */
#define MBEDTLS_SSL_TLS_C
#define MBEDTLS_SSL_CLI_C
#define MBEDTLS_SSL_PROTO_TLS1_2
#define MBEDTLS_SSL_ENCRYPT_THEN_MAC
#define MBEDTLS_SSL_EXTENDED_MASTER_SECRET

/* ── X.509 / ASN.1 / OID ────────────────────────────────────────────────── */
#define MBEDTLS_X509_USE_C
#define MBEDTLS_X509_CRT_PARSE_C
#define MBEDTLS_PK_C
#define MBEDTLS_PK_PARSE_C
#define MBEDTLS_ASN1_PARSE_C
#define MBEDTLS_ASN1_WRITE_C
#define MBEDTLS_OID_C

/* ── RNG ─────────────────────────────────────────────────────────────────── */
#define MBEDTLS_CTR_DRBG_C
#define MBEDTLS_ENTROPY_C

/* ── Misc ────────────────────────────────────────────────────────────────── */
#define MBEDTLS_ERROR_C

#include "mbedtls/check_config.h"
#endif
/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The most RSA work that a signed file or its catalogs can cause, counted and not timed
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <stdio.h>
#include <stdlib.h>
#include <mbedtls/x509_crt.h>

static int TestParseRoot(mbedtls_x509_crt *Chain, const unsigned char *Data, size_t Size);
#define mbedtls_x509_crt_parse_der TestParseRoot
#include "authenticode.c"
#undef mbedtls_x509_crt_parse_der

#define NOW 1798675200 /* 2026-12-31 */
#define MAX_OPERATIONS 266 /* 7 signatures and 7 timestamps, 9 certificates each with 2 candidates, and the content */
#define MAX_EXPONENT_BITS 63
#define MAX_KEY_BITS 4096

typedef struct _TEST_FILE
{
    unsigned char Data[262144];
    size_t Size;
} TEST_FILE;

static TEST_FILE TestRoot;
static unsigned int Checks, Failures, Operations;
static size_t ExponentBits, KeyBits;

#define CHECK(Condition, ...) do { ++Checks; if (!(Condition)) { ++Failures; printf("%s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int __real_mbedtls_mpi_exp_mod_unsafe(mbedtls_mpi *X, const mbedtls_mpi *A, const mbedtls_mpi *E, const mbedtls_mpi *N, mbedtls_mpi *Cache);
int __wrap_mbedtls_mpi_exp_mod_unsafe(mbedtls_mpi *X, const mbedtls_mpi *A, const mbedtls_mpi *E, const mbedtls_mpi *N, mbedtls_mpi *Cache);

/* Every check of an RSA signature goes through here once */
int
__wrap_mbedtls_mpi_exp_mod_unsafe(mbedtls_mpi *X, const mbedtls_mpi *A, const mbedtls_mpi *E, const mbedtls_mpi *N, mbedtls_mpi *Cache)
{
    ++Operations;
    if (ExponentBits < mbedtls_mpi_bitlen(E))
        ExponentBits = mbedtls_mpi_bitlen(E);
    if (KeyBits < mbedtls_mpi_bitlen(N))
        KeyBits = mbedtls_mpi_bitlen(N);
    return __real_mbedtls_mpi_exp_mod_unsafe(X, A, E, N, Cache);
}

void *
CiAllocate(size_t Count, size_t Size)
{
    return calloc(Count, Size);
}

void
CiFree(void *Memory)
{
    free(Memory);
}

/* The test root stands in for the built-in ones */
static int
TestParseRoot(mbedtls_x509_crt *Chain, const unsigned char *Data, size_t Size)
{
    (void)Size;
    return Data == CiMicrosoftRoot2010 ? mbedtls_x509_crt_parse_der(Chain, TestRoot.Data, TestRoot.Size) : 0;
}

static int
ReadBytes(void *Context, uint64_t Offset, void *Buffer, size_t Length)
{
    TEST_FILE *File = Context;

    if (Offset > File->Size || Length > File->Size - Offset)
        return 0;
    memcpy(Buffer, File->Data + Offset, Length);
    return 1;
}

static void
LoadFile(const char *Name, const char *Extension, TEST_FILE *Result)
{
    char Path[1024];
    FILE *File;

    snprintf(Path, sizeof(Path), "%s/signwork/%s.%s", CI_FIXTURES, Name, Extension);
    File = fopen(Path, "rb");
    Result->Size = File ? fread(Result->Data, 1, sizeof(Result->Data), File) : 0;
    if (File)
        fclose(File);
    CHECK(Result->Size != 0 && Result->Size != sizeof(Result->Data), "%s: not read", Path);
}

static void
StartWork(void)
{
    Operations = 0;
    ExponentBits = KeyBits = 0;
}

static void
CheckWork(const char *Name)
{
    printf("%s: %u RSA operations, exponent up to %zu bits, key up to %zu bits\n", Name, Operations, ExponentBits, KeyBits);
    CHECK(Operations <= MAX_OPERATIONS, "%s: %u RSA operations", Name, Operations);
    CHECK(ExponentBits <= MAX_EXPONENT_BITS, "%s: exponent of %zu bits", Name, ExponentBits);
    CHECK(KeyBits <= MAX_KEY_BITS, "%s: key of %zu bits", Name, KeyBits);
}

static void
TestImage(const char *Name, int Accepted)
{
    static TEST_FILE File;
    int Result;

    LoadFile(Name, "sys", &File);
    StartWork();
    Result = CiVerifyMicrosoftImage(ReadBytes, &File, File.Size, NOW);
    CHECK(Result == Accepted, "%s: %s", Name, Result ? "accepted" : "refused");
    CheckWork(Name);
}

/* An image can be in many catalogs, and all of them together have one limit */
static void
TestCatalogs(void)
{
    static TEST_FILE File, Good, Worst;
    unsigned char Sha256[64], Sha1[64];
    unsigned int Index, Work = 0;

    LoadFile("good", "sys", &File);
    LoadFile("good", "cat", &Good);
    LoadFile("worst", "cat", &Worst);
    CHECK(CiImageDigest(ReadBytes, &File, File.Size, 0, Sha256) && CiImageDigest(ReadBytes, &File, File.Size, 1, Sha1), "no digest");

    StartWork();
    CHECK(!CiCatalogListsImage(Worst.Data, Worst.Size, Sha256, Sha1, NOW, &Work), "the worst catalog is accepted");
    CHECK(Operations != 0, "the worst catalog costs nothing");
    CHECK(CiCatalogListsImage(Good.Data, Good.Size, Sha256, Sha1, NOW, &Work), "the good catalog after a bad one is refused");
    for (Index = 0; Index < 40; ++Index)
        CHECK(!CiCatalogListsImage(Worst.Data, Worst.Size, Sha256, Sha1, NOW, &Work), "the worst catalog is accepted");
    CheckWork("catalogs");
    CHECK(!CiCatalogListsImage(Good.Data, Good.Size, Sha256, Sha1, NOW, &Work), "the good catalog is accepted beyond the limit");
}

int
main(void)
{
    LoadFile("root", "der", &TestRoot);

    TestImage("good", 1);
    TestImage("nested6", 1);
    TestImage("nested7", 0);
    TestImage("noattrs", 0);
    TestImage("exponent63", 1);
    TestImage("exponent64", 0);
    TestImage("issuer63", 1);
    TestImage("issuer64", 0);
    TestImage("key4096", 1);
    TestImage("key4104", 0);
    TestImage("unused", 1);
    TestImage("slowest", 0);
    TestImage("worst", 0);
    TestCatalogs();

    printf("%u checks, %u failures\n", Checks, Failures);
    return Failures != 0;
}

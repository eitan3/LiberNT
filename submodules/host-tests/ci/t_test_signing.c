/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Which signatures count with test signing on, and that none of them counts as Microsoft's
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libernt/ci.h>
#include <mbedtls/bignum.h>

#define NOW 1798675200 /* 2026-12-31 */
#define MAX_OPERATIONS 77 /* 7 signatures over the content and 10 certificates each */
#define MAX_EXPONENT_BITS 63
#define MAX_KEY_BITS 4096

typedef struct _TEST_FILE
{
    unsigned char Data[65536];
    size_t Size;
} TEST_FILE;

static unsigned int Checks, Failures, Operations;
static size_t ExponentBits, KeyBits;
static unsigned int Allocations, FailedAllocation;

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
    return ++Allocations == FailedAllocation ? NULL : calloc(Count, Size);
}

void
CiFree(void *Memory)
{
    free(Memory);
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

    snprintf(Path, sizeof(Path), "%s/testsign/%s.%s", CI_FIXTURES, Name, Extension);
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
    CHECK(Operations <= MAX_OPERATIONS, "%s: %u RSA operations", Name, Operations);
    CHECK(ExponentBits <= MAX_EXPONENT_BITS, "%s: exponent of %zu bits", Name, ExponentBits);
    CHECK(KeyBits <= MAX_KEY_BITS, "%s: key of %zu bits", Name, KeyBits);
}

/* Without memory for one step the answer may only change to a refusal */
static void
TestNoMemory(const char *Name, TEST_FILE *File, const TEST_FILE *Catalog, int Accepted)
{
    unsigned char Sha256[64], Sha1[64];
    unsigned int Work, Failed = 0;
    int Result;

    if (Catalog)
        CHECK(CiImageDigest(ReadBytes, File, File->Size, 0, Sha256) && CiImageDigest(ReadBytes, File, File->Size, 1, Sha1), "%s: no digest", Name);
    do
    {
        Allocations = Work = 0;
        FailedAllocation = ++Failed;
        Result = Catalog ? CiTestCatalogListsImage(Catalog->Data, Catalog->Size, Sha256, Sha1, NOW, &Work) :
                           CiVerifyTestImage(ReadBytes, File, File->Size, NOW);
        if (Allocations >= Failed)
            CHECK(Accepted || !Result, "%s: accepted although allocation %u failed", Name, Failed);
    } while (Allocations >= Failed);
    FailedAllocation = 0;
}

static void
TestImage(const char *Name, int Accepted)
{
    static TEST_FILE File;
    int Result;

    LoadFile(Name, "sys", &File);
    StartWork();
    Result = CiVerifyTestImage(ReadBytes, &File, File.Size, NOW);
    CheckWork(Name);
    CHECK(Result == Accepted, "%s: %s", Name, Result ? "accepted" : "refused");
    CHECK(!CiVerifyMicrosoftImage(ReadBytes, &File, File.Size, NOW), "%s: accepted as Microsoft's", Name);
    TestNoMemory(Name, &File, NULL, Accepted);
}

static void
TestCatalog(const char *Name, int Accepted)
{
    static TEST_FILE File, Catalog;
    unsigned char Sha256[64], Sha1[64];
    unsigned int Work = 0, MicrosoftWork = 0, Index;
    int Result;

    LoadFile(Name, "sys", &File);
    LoadFile(Name, "cat", &Catalog);
    CHECK(!CiVerifyTestImage(ReadBytes, &File, File.Size, NOW), "%s: accepted without its catalog", Name);
    CHECK(CiImageDigest(ReadBytes, &File, File.Size, 0, Sha256) && CiImageDigest(ReadBytes, &File, File.Size, 1, Sha1),
          "%s: no digest", Name);
    Result = CiTestCatalogListsImage(Catalog.Data, Catalog.Size, Sha256, Sha1, NOW, &Work);
    CHECK(Result == Accepted, "%s: %s", Name, Result ? "accepted" : "refused");
    CHECK(!CiCatalogListsImage(Catalog.Data, Catalog.Size, Sha256, Sha1, NOW, &MicrosoftWork), "%s: accepted as Microsoft's", Name);
    TestNoMemory(Name, &File, &Catalog, Accepted);
    Sha256[0] ^= 1;
    CHECK(!CiTestCatalogListsImage(Catalog.Data, Catalog.Size, Sha256, Sha1, NOW, &Work), "%s: another file accepted", Name);
    Sha256[0] ^= 1;

    /* All catalogs of one image share the limit */
    StartWork();
    for (Work = 0, Index = 0; Index < 2 * MAX_OPERATIONS; ++Index)
        CiTestCatalogListsImage(Catalog.Data, Catalog.Size, Sha256, Sha1, NOW, &Work);
    CheckWork(Name);
}

static void
TestEveryByte(void)
{
    static TEST_FILE File;
    size_t Header, Certificate, Offset;

    LoadFile("chain", "sys", &File);
    Header = File.Data[60] + 24;
    Certificate = File.Data[Header + 144] | File.Data[Header + 145] << 8;
    CHECK(Certificate > Header && Certificate < File.Size, "certificate at %zu", Certificate);
    for (Offset = 0; Offset < File.Size; ++Offset)
    {
        File.Data[Offset] ^= 1;
        if (Offset >= Certificate || (Offset >= Header + 64 && Offset < Header + 68))
            CiVerifyTestImage(ReadBytes, &File, File.Size, NOW);
        else
            CHECK(!CiVerifyTestImage(ReadBytes, &File, File.Size, NOW), "byte %zu changed and accepted", Offset);
        File.Data[Offset] ^= 1;
    }
    CHECK(CiVerifyTestImage(ReadBytes, &File, File.Size, NOW), "the unchanged file is refused");
}

/* Returns the offset of a DER value's contents */
static size_t
Contents(const TEST_FILE *File, size_t Offset, size_t *Length)
{
    size_t Count = File->Data[Offset + 1], Index;

    *Length = Count;
    if (Count < 128)
        return Offset + 2;
    for (*Length = Index = 0; Index < (Count & 127); ++Index)
        *Length = *Length << 8 | File->Data[Offset + 2 + Index];
    return Offset + 2 + Index;
}

/* Windows 11 reads the fields of every certificate that comes with the signature, also of one outside the chain */
static void
TestFields(const char *Name, int InChain)
{
    static const char *const Fields[] = { "version", "serial number", "algorithm", "issuer", "dates", "name", "key", "extensions",
                                          "outer algorithm", "signature" };
    static const unsigned char Version[] = { 0xa0, 3, 2, 1, 2 };
    static TEST_FILE File;
    size_t Offset, Next, Length, Found = 0;
    unsigned int Field;
    unsigned char *Byte;

    LoadFile(Name, "sys", &File);
    /* The second certificate, the first one is the signer's */
    for (Offset = 0; Offset + sizeof(Version) <= File.Size && Found < 2; ++Offset)
        Found += !memcmp(File.Data + Offset, Version, sizeof(Version));
    CHECK(Found == 2, "%s: %zu certificates", Name, Found);
    if (Found != 2)
        return;
    --Offset;

    for (Field = 0; Field < sizeof(Fields) / sizeof(Fields[0]); ++Field, Offset = Next)
    {
        Next = Contents(&File, Offset, &Length);
        Byte = &File.Data[Next - 1];
        Next += Length;
        CHECK(Next <= File.Size, "%s: %s ends at %zu", Name, Fields[Field], Next);
        if (Next > File.Size)
            return;

        File.Data[Offset] ^= 8;
        /* Outside the chain anything but broken extensions may follow the key */
        CHECK(CiVerifyTestImage(ReadBytes, &File, File.Size, NOW) == (Field == 7 && !InChain), "%s: type of the %s", Name, Fields[Field]);
        File.Data[Offset] ^= 8;

        CHECK(*Byte != 0xff && *Byte != 0x7f, "%s: length of the %s", Name, Fields[Field]);
        ++*Byte;
        CHECK(CiVerifyTestImage(ReadBytes, &File, File.Size, NOW) == (Field == 6 && !InChain), "%s: length of the %s", Name, Fields[Field]);
        --*Byte;
    }
    CHECK(CiVerifyTestImage(ReadBytes, &File, File.Size, NOW), "%s: the unchanged file is refused", Name);
}

/* The answers of Windows 11 to the same signatures, whether or not the certificates were installed */
int
main(void)
{
    TestImage("self", 1);
    TestImage("chain", 1);
    TestImage("noroot", 1);
    TestImage("nochain", 1);
    TestImage("expired", 1);
    TestImage("future", 1);
    TestImage("nousage", 1);
    TestImage("keyusage", 1);
    TestImage("caserver", 1);
    TestImage("unknown", 1);
    TestImage("notca", 1);
    TestImage("rsa1024", 1);
    TestImage("certsha1", 1);
    TestImage("badother", 1);
    TestImage("othersig", 1);
    TestImage("noattrs", 1);
    TestImage("sha1", 1);
    TestImage("sha384", 1);
    TestImage("sha512", 1);
    TestImage("nested", 1);

    TestImage("key1024", 1);
    TestImage("cakey1024", 1);
    TestImage("key4096", 1);
    TestImage("cakey4096", 1);
    TestImage("exp63", 1);
    TestImage("caexp63", 1);
    TestImage("many", 1);
    TestImage("rightfirst", 1);
    TestImage("eleventh", 1);
    TestImage("ring", 1);
    TestImage("badstamp", 1);
    TestImage("nested6", 1);

    TestImage("unsigned", 0);
    TestImage("changed", 0);
    TestImage("nocert", 0);
    TestImage("server", 0);
    TestImage("anyusage", 0);
    TestImage("badcert", 0);
    TestImage("badissuer", 0);
    TestImage("badroot", 0);
    TestImage("otherkey", 0);
    TestImage("badsig", 0);
    TestImage("baddigest", 0);

    TestImage("key1016", 0);
    TestImage("cakey1016", 0);
    TestImage("key4104", 0);
    TestImage("cakey4104", 0);
    TestImage("exp64", 0);
    TestImage("caexp64", 0);
    TestImage("exp1016", 0);
    TestImage("caexp1016", 0);
    TestImage("rightlast", 0);
    TestImage("tenth", 0);
    TestImage("nested7", 0);

    TestCatalog("catalog", 1);
    TestCatalog("catexpired", 1);
    TestCatalog("catserver", 0);

    TestEveryByte();
    TestFields("noroot", 1);
    TestFields("badother", 0);

    printf("%u checks, %u failures\n", Checks, Failures);
    return Failures != 0;
}

/*
 * PROJECT:     LiberNT Code Integrity
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Bounded PE Authenticode and RFC 3161 verification
 * COPYRIGHT:   Copyright 2026 Ahmed ARIF
 *
 * Formats: PE/COFF Authenticode, RFC 5652 SignedData and RFC 3161 TSTInfo.
 * RSA and certificate-chain validation are provided by Mbed TLS.
 */

#include <libernt/ci.h>
#include <string.h>
#include <mbedtls/md.h>
#include <mbedtls/oid.h>
#include <mbedtls/x509_crt.h>
#include "roots.h"

#define CI_MAX_CERTIFICATES 16
#define CI_MAX_NESTED_SIGNATURES 6
#define CI_MAX_SECTIONS 96
#define CI_MAX_CERTIFICATE_BYTES (1024 * 1024)
#define CI_HASH_BUFFER_SIZE 65536
#define CI_MAX_KEY_BITS 4096
#define CI_MAX_EXPONENT_BITS 63
#define CI_MIN_TEST_KEY_BITS 1024
#define CI_MAX_TEST_CHAIN 10
/* For each certificate Mbed TLS may try a root and one that came with the signature, and the content adds one more */
#define CI_SIGNER_RSA_CHECKS (2 * (MBEDTLS_X509_MAX_INTERMEDIATE_CA + 1) + 1)
/* The most that one image can need: every signature has a signer and a timestamp */
#define CI_MAX_RSA_CHECKS ((CI_MAX_NESTED_SIGNATURES + 1) * 2 * CI_SIGNER_RSA_CHECKS)
/* A test signature costs one check for the content and one for each certificate of the chain */
#define CI_MAX_TEST_RSA_CHECKS ((CI_MAX_NESTED_SIGNATURES + 1) * (CI_MAX_TEST_CHAIN + 1))
#define CI_OID_EQUAL(Value, Oid) ((Value).Tag == 6 && (Value).Size == sizeof(Oid) - 1 && !memcmp((Value).Data, Oid, sizeof(Oid) - 1))

static const char CiSignedDataOid[] = "\x2a\x86\x48\x86\xf7\x0d\x01\x07\x02";
static const char CiSpcIndirectDataOid[] = "\x2b\x06\x01\x04\x01\x82\x37\x02\x01\x04";
static const char CiSpcPeImageOid[] = "\x2b\x06\x01\x04\x01\x82\x37\x02\x01\x0f";
static const char CiContentTypeOid[] = "\x2a\x86\x48\x86\xf7\x0d\x01\x09\x03";
static const char CiMessageDigestOid[] = "\x2a\x86\x48\x86\xf7\x0d\x01\x09\x04";
static const char CiTimestampOid[] = "\x2a\x86\x48\x86\xf7\x0d\x01\x09\x10\x02\x0e";
static const char CiMicrosoftTimestampOid[] = "\x2b\x06\x01\x04\x01\x82\x37\x03\x03\x01";
static const char CiTstInfoOid[] = "\x2a\x86\x48\x86\xf7\x0d\x01\x09\x10\x01\x04";
static const char CiNestedSignatureOid[] = "\x2b\x06\x01\x04\x01\x82\x37\x02\x04\x01";
static const char CiCtlOid[] = "\x2b\x06\x01\x04\x01\x82\x37\x0a\x01";

#define CI_CONTENT_INDIRECT  0
#define CI_CONTENT_TIMESTAMP 1
#define CI_CONTENT_CTL       2

typedef enum _CI_SIGNER
{
    CiSignerMicrosoft,
    CiSignerTimestamp,
    CiSignerTest
} CI_SIGNER;

typedef struct _CI_DER
{
    const unsigned char *Start;
    const unsigned char *Data;
    size_t Size;
    unsigned int Tag;
} CI_DER;

typedef struct _CI_CURSOR
{
    const unsigned char *Data;
    size_t Size;
} CI_CURSOR;

typedef struct _CI_SIGNED_DATA
{
    CI_DER ContentType;
    CI_DER Content;
    CI_DER Certificates[CI_MAX_CERTIFICATES];
    CI_DER CertificateSet;
    unsigned int CertificateCount;
    CI_DER Issuer;
    CI_DER Serial;
    CI_DER Attributes;
    CI_DER Signature;
    CI_DER ExtraAttributes;
    mbedtls_md_type_t DigestType;
} CI_SIGNED_DATA;

typedef struct _CI_SECTION
{
    uint32_t Offset;
    uint32_t Size;
} CI_SECTION;

typedef struct _CI_IMAGE
{
    CI_READ_FILE Read;
    void *Context;
    unsigned char *Buffer;
    uint32_t NtOffset;
    uint32_t DirectoryOffset;
    uint32_t HeaderSize;
    uint32_t CertificateOffset;
    uint32_t Count;
    uint64_t Sum;
    CI_SECTION Sections[CI_MAX_SECTIONS];
} CI_IMAGE;

static CI_CURSOR
CiContents(CI_DER Value)
{
    CI_CURSOR Cursor = {Value.Data, Value.Size};
    return Cursor;
}

static size_t
CiEncodedSize(CI_DER Value)
{
    return (size_t)(Value.Data - Value.Start) + Value.Size;
}

static int
CiReadDer(CI_CURSOR *Cursor, unsigned int Tag, CI_DER *Value)
{
    size_t Length, Header = 2, Count, Index;

    if (Cursor->Size < 2 || (Cursor->Data[0] & 31) == 31 || Cursor->Data[0] != Tag)
        return 0;
    Length = Cursor->Data[1];
    if (Length & 0x80)
    {
        Count = Length & 0x7f;
        if (!Count || Count > sizeof(size_t) || Count > Cursor->Size - Header || !Cursor->Data[2])
            return 0;
        Length = 0;
        for (Index = 0; Index < Count; ++Index)
            Length = (Length << 8) | Cursor->Data[Header++];
        if (Length < 128)
            return 0;
    }
    if (Length > Cursor->Size - Header)
        return 0;
    Value->Start = Cursor->Data;
    Value->Data = Cursor->Data + Header;
    Value->Size = Length;
    Value->Tag = Tag;
    Cursor->Data += Header + Length;
    Cursor->Size -= Header + Length;
    return 1;
}

static int
CiEqual(CI_DER Left, CI_DER Right)
{
    return Left.Tag == Right.Tag && Left.Size == Right.Size && !memcmp(Left.Data, Right.Data, Left.Size);
}

static int
CiReadAnyDigest(CI_CURSOR *Cursor, mbedtls_md_type_t *Type)
{
    CI_DER Sequence, Oid, Null;
    CI_CURSOR Algorithm;
    mbedtls_asn1_buf Buffer;

    if (!CiReadDer(Cursor, 0x30, &Sequence))
        return 0;
    Algorithm = CiContents(Sequence);
    if (!CiReadDer(&Algorithm, 6, &Oid))
        return 0;
    if (Algorithm.Size && (!CiReadDer(&Algorithm, 5, &Null) || Null.Size || Algorithm.Size))
        return 0;
    Buffer.tag = 6;
    Buffer.p = (unsigned char *)Oid.Data;
    Buffer.len = Oid.Size;
    return !mbedtls_oid_get_md_alg(&Buffer, Type);
}

static int
CiTrustedDigest(mbedtls_md_type_t Type)
{
    return Type == MBEDTLS_MD_SHA256 || Type == MBEDTLS_MD_SHA384 || Type == MBEDTLS_MD_SHA512;
}

static int
CiReadAlgorithm(CI_CURSOR *Cursor, mbedtls_md_type_t *Type)
{
    return CiReadAnyDigest(Cursor, Type) && CiTrustedDigest(*Type);
}

static int
CiSignerDigest(mbedtls_md_type_t Type, CI_SIGNER Signer)
{
    return CiTrustedDigest(Type) || (Signer == CiSignerTest && Type == MBEDTLS_MD_SHA1);
}

static int
CiParseSignedData(CI_DER Input, int Kind, CI_SIGNER Signer, CI_SIGNED_DATA *Signed)
{
    CI_CURSOR Cursor = CiContents(Input), Inner, Fields;
    CI_DER Value, Oid, Wrapped, Sequence, Version, Information;
    mbedtls_md_type_t SignerDigest;

    memset(Signed, 0, sizeof(*Signed));
    if (!CiReadDer(&Cursor, 6, &Oid) || !CI_OID_EQUAL(Oid, CiSignedDataOid) || !CiReadDer(&Cursor, 0xa0, &Wrapped) || Cursor.Size)
        return 0;
    Cursor = CiContents(Wrapped);
    if (!CiReadDer(&Cursor, 0x30, &Sequence) || Cursor.Size)
        return 0;
    Cursor = CiContents(Sequence);
    if (!CiReadDer(&Cursor, 2, &Version) || Version.Size != 1 || Version.Data[0] != (Kind == CI_CONTENT_TIMESTAMP ? 3 : 1))
        return 0;
    if (!CiReadDer(&Cursor, 0x31, &Value))
        return 0;
    Inner = CiContents(Value);
    if (!CiReadAnyDigest(&Inner, &Signed->DigestType) || Inner.Size)
        return 0;
    if (!CiReadDer(&Cursor, 0x30, &Sequence))
        return 0;
    Inner = CiContents(Sequence);
    if (!CiReadDer(&Inner, 6, &Signed->ContentType) || !CiReadDer(&Inner, 0xa0, &Wrapped) || Inner.Size)
        return 0;
    if (Kind == CI_CONTENT_TIMESTAMP ? !CI_OID_EQUAL(Signed->ContentType, CiTstInfoOid) :
        Kind == CI_CONTENT_CTL ? !CI_OID_EQUAL(Signed->ContentType, CiCtlOid) :
        !CI_OID_EQUAL(Signed->ContentType, CiSpcIndirectDataOid))
        return 0;
    Inner = CiContents(Wrapped);
    if (!CiReadDer(&Inner, Kind == CI_CONTENT_TIMESTAMP ? 4 : 0x30, &Signed->Content) || Inner.Size)
        return 0;
    if (!CiReadDer(&Cursor, 0xa0, &Signed->CertificateSet))
        return 0;
    Inner = CiContents(Signed->CertificateSet);
    while (Inner.Size)
    {
        /* Attribute certificates are not public-key certificates or trust anchors. */
        if (Inner.Data[0] == 0xa1 || Inner.Data[0] == 0xa2)
        {
            if (!CiReadDer(&Inner, Inner.Data[0], &Value))
                return 0;
            continue;
        }
        if (!CiReadDer(&Inner, 0x30, &Value))
            return 0;
        if (Signed->CertificateCount < CI_MAX_CERTIFICATES)
            Signed->Certificates[Signed->CertificateCount] = Value;
        else if (Signer != CiSignerTest)
            return 0;
        ++Signed->CertificateCount;
    }
    if (!Signed->CertificateCount)
        return 0;
    if (Cursor.Size && Cursor.Data[0] == 0xa1 && !CiReadDer(&Cursor, 0xa1, &Value))
        return 0;
    if (!CiReadDer(&Cursor, 0x31, &Value) || Cursor.Size)
        return 0;
    Inner = CiContents(Value);
    if (!CiReadDer(&Inner, 0x30, &Information) || Inner.Size)
        return 0;
    Inner = CiContents(Information);
    if (!CiReadDer(&Inner, 2, &Version) || Version.Size != 1 || Version.Data[0] != 1 || !CiReadDer(&Inner, 0x30, &Value))
        return 0;
    Fields = CiContents(Value);
    if (!CiReadDer(&Fields, 0x30, &Signed->Issuer) || !CiReadDer(&Fields, 2, &Signed->Serial) || Fields.Size)
        return 0;
    if (!CiReadAnyDigest(&Inner, &SignerDigest) || SignerDigest != Signed->DigestType)
        return 0;
    if ((Signer != CiSignerTest || (Inner.Size && Inner.Data[0] == 0xa0)) && !CiReadDer(&Inner, 0xa0, &Signed->Attributes))
        return 0;
    if (!CiReadDer(&Inner, 0x30, &Value))
        return 0;
    Fields = CiContents(Value);
    if (!CiReadDer(&Fields, 6, &Oid))
        return 0;
    /* RSA PKCS#1 v1.5; reject an unimplemented algorithm instead of guessing. */
    if (!CI_OID_EQUAL(Oid, MBEDTLS_OID_PKCS1_RSA) && !CI_OID_EQUAL(Oid, MBEDTLS_OID_PKCS1_SHA256) && !CI_OID_EQUAL(Oid, MBEDTLS_OID_PKCS1_SHA384) && !CI_OID_EQUAL(Oid, MBEDTLS_OID_PKCS1_SHA512))
        return 0;
    if (Fields.Size && (!CiReadDer(&Fields, 5, &Value) || Value.Size || Fields.Size))
        return 0;
    if (!CiReadDer(&Inner, 4, &Signed->Signature))
        return 0;
    if (Inner.Size && !CiReadDer(&Inner, 0xa1, &Signed->ExtraAttributes))
        return 0;
    return !Inner.Size;
}

static int
CiFindAttribute(CI_DER Attributes, const char *Oid, size_t OidSize, CI_DER *Result)
{
    CI_CURSOR Cursor = CiContents(Attributes), Inner, Values;
    CI_DER Sequence, Type, Set;
    int Found = 0;

    while (Cursor.Size)
    {
        if (!CiReadDer(&Cursor, 0x30, &Sequence))
            return 0;
        Inner = CiContents(Sequence);
        if (!CiReadDer(&Inner, 6, &Type) || !CiReadDer(&Inner, 0x31, &Set) || Inner.Size)
            return 0;
        if (Type.Size != OidSize || memcmp(Type.Data, Oid, OidSize))
            continue;
        Values = CiContents(Set);
        if (Found || !Values.Size || !CiReadDer(&Values, Values.Data[0], Result) || Values.Size)
            return 0;
        Found = 1;
    }
    return Found;
}

static int
CiHash(mbedtls_md_type_t Type, const unsigned char *Data, size_t Size, unsigned char Digest[64])
{
    const mbedtls_md_info_t *Info = mbedtls_md_info_from_type(Type);
    return Info && !mbedtls_md(Info, Data, Size, Digest);
}

int
CiSha256(const unsigned char *Data, size_t Size, unsigned char Digest[32])
{
    unsigned char Full[64];

    if (!CiHash(MBEDTLS_MD_SHA256, Data, Size, Full))
        return 0;

    memcpy(Digest, Full, 32);
    return 1;
}

static int
CiCheckAttributes(CI_SIGNED_DATA *Signed, unsigned char Digest[64])
{
    CI_DER Type, Hash;
    mbedtls_md_context_t Context;
    const mbedtls_md_info_t *Info = mbedtls_md_info_from_type(Signed->DigestType);
    unsigned char SetTag = 0x31;
    int Result = 0;

    if (!Info || !CiFindAttribute(Signed->Attributes, CiContentTypeOid, sizeof(CiContentTypeOid) - 1, &Type) || !CiEqual(Type, Signed->ContentType))
        return 0;
    if (!CiFindAttribute(Signed->Attributes, CiMessageDigestOid, sizeof(CiMessageDigestOid) - 1, &Hash) || Hash.Tag != 4 || Hash.Size != mbedtls_md_get_size(Info))
        return 0;
    if (!CiHash(Signed->DigestType, Signed->Content.Data, Signed->Content.Size, Digest) || memcmp(Hash.Data, Digest, Hash.Size))
        return 0;
    mbedtls_md_init(&Context);
    if (!mbedtls_md_setup(&Context, Info, 0) && !mbedtls_md_starts(&Context) && !mbedtls_md_update(&Context, &SetTag, 1) && !mbedtls_md_update(&Context, Signed->Attributes.Start + 1, CiEncodedSize(Signed->Attributes) - 1) && !mbedtls_md_finish(&Context, Digest))
        Result = 1;
    mbedtls_md_free(&Context);
    return Result;
}

static uint64_t
CiTime(const mbedtls_x509_time *Time)
{
    static const unsigned short BeforeMonth[] = {0, 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    uint64_t Days;
    int Year = Time->year - 1;

    if (Time->year < 1970 || Time->mon < 1 || Time->mon > 12 || Time->day < 1 || Time->day > 31)
        return 0;
    Days = 365ULL * (Time->year - 1970) + Year / 4 - Year / 100 + Year / 400 - 477;
    Days += BeforeMonth[Time->mon] + Time->day - 1;
    if (Time->mon > 2 && !(Time->year % 4) && (Time->year % 100 || !(Time->year % 400)))
        ++Days;
    return ((Days * 24 + Time->hour) * 60 + Time->min) * 60 + Time->sec;
}

typedef struct _CI_CHAIN
{
    uint64_t Time;
    unsigned int Count;
} CI_CHAIN;

static int
CiCheckCertificate(void *Context, mbedtls_x509_crt *Certificate, int Depth, uint32_t *Flags)
{
    CI_CHAIN *Chain = Context;
    uint64_t Time = Chain->Time;
    (void)Depth;
    ++Chain->Count;
    if (Time < CiTime(&Certificate->valid_from))
        *Flags |= MBEDTLS_X509_BADCERT_FUTURE;
    if (Time > CiTime(&Certificate->valid_to))
        *Flags |= MBEDTLS_X509_BADCERT_EXPIRED;
    return 0;
}

static int
CiMicrosoftPublisher(const mbedtls_x509_crt *Certificate)
{
    const mbedtls_x509_name *Name;
    static const char Microsoft[] = "Microsoft Corporation";

    for (Name = &Certificate->subject; Name; Name = Name->next)
    {
        if (MBEDTLS_OID_CMP(MBEDTLS_OID_AT_ORGANIZATION, &Name->oid) == 0 && Name->val.len == sizeof(Microsoft) - 1 && !memcmp(Name->val.p, Microsoft, sizeof(Microsoft) - 1))
            return 1;
    }
    return 0;
}

/* RFC 5280 6.1.1: any policy is acceptable here, so a critical policies extension restricts nothing. Every other unknown critical extension does. */
static int
CiAcceptPolicies(void *Context, const mbedtls_x509_crt *Certificate, const mbedtls_x509_buf *Oid, int Critical, const unsigned char *Start, const unsigned char *End)
{
    (void)Context;
    (void)Certificate;
    (void)Critical;
    (void)Start;
    (void)End;
    return MBEDTLS_OID_CMP(MBEDTLS_OID_CERTIFICATE_POLICIES, Oid) ? MBEDTLS_ERR_X509_FEATURE_UNAVAILABLE : 0;
}

static int
CiParseCertificate(mbedtls_x509_crt *Chain, CI_DER Certificate)
{
    return !mbedtls_x509_crt_parse_der_with_ext_cb(Chain, Certificate.Start, CiEncodedSize(Certificate), 1, CiAcceptPolicies, NULL);
}

/* The time of a check grows with the key and with the public exponent, and the file chooses both */
static int
CiKeyInLimits(const mbedtls_x509_crt *Certificate)
{
    const mbedtls_rsa_context *Key = mbedtls_pk_rsa(Certificate->pk);

    return Key && mbedtls_mpi_bitlen(&Key->MBEDTLS_PRIVATE(N)) <= CI_MAX_KEY_BITS && mbedtls_mpi_bitlen(&Key->MBEDTLS_PRIVATE(E)) <= CI_MAX_EXPONENT_BITS;
}

static int
CiAcceptExtensions(void *Context, const mbedtls_x509_crt *Certificate, const mbedtls_x509_buf *Oid, int Critical, const unsigned char *Start, const unsigned char *End)
{
    (void)Context;
    (void)Certificate;
    (void)Oid;
    (void)Critical;
    (void)Start;
    (void)End;
    return 0;
}

/* Returns 0 or an Mbed TLS error */
static int
CiParseTestCertificate(mbedtls_x509_crt *Chain, CI_DER Certificate)
{
    return mbedtls_x509_crt_parse_der_with_ext_cb(Chain, Certificate.Start, CiEncodedSize(Certificate), 1, CiAcceptExtensions, NULL);
}

/* Mbed TLS adds a detail in the low 7 bits of an error */
static int
CiUnknownSignatureKind(int Error)
{
    return Error < 0 && (-Error & ~0x7f) == -MBEDTLS_ERR_X509_UNKNOWN_SIG_ALG;
}

/* A usage list has to name code signing; "any usage" is not enough */
static int
CiTestPurpose(const mbedtls_x509_crt *Certificate)
{
    const mbedtls_x509_sequence *Usage;

    if (!mbedtls_x509_crt_has_ext_type(Certificate, MBEDTLS_X509_EXT_EXTENDED_KEY_USAGE))
        return 1;
    for (Usage = &Certificate->ext_key_usage; Usage; Usage = Usage->next)
    {
        if (!MBEDTLS_OID_CMP(MBEDTLS_OID_CODE_SIGNING, &Usage->buf))
            return 1;
    }
    return 0;
}

static int
CiIssued(mbedtls_x509_crt *Issuer, const mbedtls_x509_crt *Certificate)
{
    mbedtls_md_type_t Type = Certificate->MBEDTLS_PRIVATE(sig_md);
    const mbedtls_x509_buf *Signature = &Certificate->MBEDTLS_PRIVATE(sig);
    unsigned char Digest[64];

    return CiSignerDigest(Type, CiSignerTest) && CiHash(Type, Certificate->tbs.p, Certificate->tbs.len, Digest) &&
           !mbedtls_pk_verify(&Issuer->pk, Type, Digest, 0, Signature->p, Signature->len);
}

static int
CiReadTime(CI_CURSOR *Cursor)
{
    CI_DER Value;

    return Cursor->Size && (Cursor->Data[0] == 0x17 || Cursor->Data[0] == 0x18) && CiReadDer(Cursor, Cursor->Data[0], &Value);
}

static int
CiReadCertificateFields(CI_DER Certificate, CI_DER *Serial, CI_DER *Issuer, CI_DER *Subject)
{
    CI_CURSOR Outer = CiContents(Certificate), Fields, Inner;
    CI_DER Value;

    if (Certificate.Tag != 0x30 || !CiReadDer(&Outer, 0x30, &Value))
        return 0;
    Fields = CiContents(Value);
    if (Fields.Size && Fields.Data[0] == 0xa0)
    {
        if (!CiReadDer(&Fields, 0xa0, &Value))
            return 0;
        Inner = CiContents(Value);
        if (!CiReadDer(&Inner, 2, &Value))
            return 0;
    }
    if (!CiReadDer(&Fields, 2, Serial) || !CiReadDer(&Fields, 0x30, &Value) || !CiReadDer(&Fields, 0x30, Issuer) ||
        !CiReadDer(&Fields, 0x30, &Value))
        return 0;
    Inner = CiContents(Value);
    if (!CiReadTime(&Inner) || !CiReadTime(&Inner))
        return 0;
    if (!CiReadDer(&Fields, 0x30, Subject) || !CiReadDer(&Fields, 0x30, &Value))
        return 0;
    if (Fields.Size && Fields.Data[0] == 0xa3 && !CiReadDer(&Fields, 0xa3, &Value))
        return 0;
    return CiReadDer(&Outer, 0x30, &Value) && CiReadDer(&Outer, 3, &Value);
}

/* Windows refuses a signature that comes with a certificate it cannot read, in the chain or not */
static int
CiTestCertificatesReadable(const CI_SIGNED_DATA *Signed)
{
    CI_CURSOR Cursor = CiContents(Signed->CertificateSet);
    CI_DER Certificate, Serial, Issuer, Subject;

    while (Cursor.Size)
    {
        if (!CiReadDer(&Cursor, Cursor.Data[0], &Certificate) ||
            (Certificate.Tag == 0x30 && !CiReadCertificateFields(Certificate, &Serial, &Issuer, &Subject)))
            return 0;
    }
    return 1;
}

/* The first certificate with this subject, or with this issuer and serial number */
static int
CiFindCertificate(const CI_SIGNED_DATA *Signed, const mbedtls_x509_buf *Subject, CI_DER *Certificate)
{
    CI_CURSOR Cursor = CiContents(Signed->CertificateSet);
    CI_DER Serial, Issuer, Name;

    while (Cursor.Size && CiReadDer(&Cursor, Cursor.Data[0], Certificate))
    {
        if (!CiReadCertificateFields(*Certificate, &Serial, &Issuer, &Name))
            continue;
        if (Subject ? CiEncodedSize(Name) == Subject->len && !memcmp(Name.Start, Subject->p, Subject->len) :
            CiEqual(Issuer, Signed->Issuer) && CiEqual(Serial, Signed->Serial))
            return 1;
    }
    return 0;
}

static int
CiTestKeyInLimits(const mbedtls_x509_crt *Certificate)
{
    return CiKeyInLimits(Certificate) && mbedtls_pk_get_bitlen(&Certificate->pk) >= CI_MIN_TEST_KEY_BITS;
}

/* The chain may end anywhere, but every issuer that comes with the signature has to have signed its part, up to the depth Windows checks */
static int
CiVerifyTestChain(const CI_SIGNED_DATA *Signed, const mbedtls_x509_crt *Leaf, unsigned int *Checks)
{
    const mbedtls_x509_crt *Current = Leaf;
    mbedtls_x509_crt Links[2], *Issuer;
    CI_DER Encoded;
    unsigned int Depth;
    int Result = 1, Last = 0, Error;

    mbedtls_x509_crt_init(&Links[0]);
    mbedtls_x509_crt_init(&Links[1]);
    for (Depth = 0; Result && !Last && Depth < CI_MAX_TEST_CHAIN; ++Depth)
    {
        Issuer = &Links[Depth & 1];
        mbedtls_x509_crt_free(Issuer);
        if (!CiFindCertificate(Signed, &Current->issuer_raw, &Encoded))
            break;
        Error = CiParseTestCertificate(Issuer, Encoded);
        /* Windows takes such an issuer for a missing one, and refuses the others that it cannot read */
        if (CiUnknownSignatureKind(Error))
            break;
        Result = !Error && CiTestKeyInLimits(Issuer) &&
                 (*Checks)++ < CI_MAX_TEST_RSA_CHECKS && CiIssued(Issuer, Current);
        Last = Result && Issuer->raw.len == Current->raw.len && !memcmp(Issuer->raw.p, Current->raw.p, Current->raw.len);
        Current = Issuer;
    }
    mbedtls_x509_crt_free(&Links[0]);
    mbedtls_x509_crt_free(&Links[1]);
    return Result;
}

/* As Windows 11 with test signing on: who issued the certificate and when it is valid do not count, but the file has to be what it signed */
static int
CiVerifyTestSigner(CI_SIGNED_DATA *Signed, unsigned int *Checks)
{
    unsigned char Digest[64];
    mbedtls_x509_crt Certificate;
    CI_DER Encoded;
    int Result;

    if (!CiSignerDigest(Signed->DigestType, CiSignerTest) || !CiTestCertificatesReadable(Signed))
        return 0;
    if (Signed->Attributes.Size ? !CiCheckAttributes(Signed, Digest) :
        !CiHash(Signed->DigestType, Signed->Content.Data, Signed->Content.Size, Digest))
        return 0;
    if (!CiFindCertificate(Signed, NULL, &Encoded))
        return 0;
    mbedtls_x509_crt_init(&Certificate);
    Result = !CiParseTestCertificate(&Certificate, Encoded) && CiTestKeyInLimits(&Certificate) && CiTestPurpose(&Certificate) &&
             (*Checks)++ < CI_MAX_TEST_RSA_CHECKS &&
             !mbedtls_pk_verify(&Certificate.pk, Signed->DigestType, Digest, 0, Signed->Signature.Data, Signed->Signature.Size) &&
             CiVerifyTestChain(Signed, &Certificate, Checks);
    mbedtls_x509_crt_free(&Certificate);
    return Result;
}

static int
CiVerifySigner(CI_SIGNED_DATA *Signed, uint64_t Time, CI_SIGNER Signer, unsigned int *Checks)
{
    int Timestamp = Signer == CiSignerTimestamp;
    mbedtls_x509_crt Chain, Roots, Candidate;
    unsigned char Digest[64];
    unsigned int Index, Leaf = CI_MAX_CERTIFICATES;
    CI_CHAIN Path = {Time, 0};
    uint32_t Flags;
    int Result = 0, Usable, Status;
    const char *Eku = Timestamp ? MBEDTLS_OID_TIME_STAMPING : MBEDTLS_OID_CODE_SIGNING;
    const mbedtls_x509_crt_profile Profile = {
        MBEDTLS_X509_ID_FLAG(MBEDTLS_MD_SHA256) | MBEDTLS_X509_ID_FLAG(MBEDTLS_MD_SHA384) | MBEDTLS_X509_ID_FLAG(MBEDTLS_MD_SHA512),
        MBEDTLS_X509_ID_FLAG(MBEDTLS_PK_RSA), 0, 2048};

    if (Signer == CiSignerTest)
        return CiVerifyTestSigner(Signed, Checks);
    if (!CiTrustedDigest(Signed->DigestType) || !CiCheckAttributes(Signed, Digest))
        return 0;
    mbedtls_x509_crt_init(&Chain);
    mbedtls_x509_crt_init(&Roots);
    for (Index = 0; Index < Signed->CertificateCount; ++Index)
    {
        mbedtls_x509_crt_init(&Candidate);
        if (CiParseCertificate(&Candidate, Signed->Certificates[Index]) && Candidate.issuer_raw.len == CiEncodedSize(Signed->Issuer) && !memcmp(Candidate.issuer_raw.p, Signed->Issuer.Start, Candidate.issuer_raw.len) && Candidate.serial.len == Signed->Serial.Size && !memcmp(Candidate.serial.p, Signed->Serial.Data, Candidate.serial.len))
            Leaf = Index;
        mbedtls_x509_crt_free(&Candidate);
        if (Leaf != CI_MAX_CERTIFICATES)
            break;
    }
    if (Leaf == CI_MAX_CERTIFICATES || !CiParseCertificate(&Chain, Signed->Certificates[Leaf]) || !CiKeyInLimits(&Chain))
        goto Exit;
    for (Index = 0; Index < Signed->CertificateCount; ++Index)
    {
        if (Index == Leaf)
            continue;
        mbedtls_x509_crt_init(&Candidate);
        Status = CiParseCertificate(&Candidate, Signed->Certificates[Index]);
        Usable = Status && CiKeyInLimits(&Candidate);
        mbedtls_x509_crt_free(&Candidate);
        /* One that no check may use does no harm as long as the chain does not need it */
        if (!Status || (Usable && !CiParseCertificate(&Chain, Signed->Certificates[Index])))
            goto Exit;
    }
    if (mbedtls_x509_crt_parse_der(&Roots, CiMicrosoftRoot2010, sizeof(CiMicrosoftRoot2010)) || mbedtls_x509_crt_parse_der(&Roots, CiMicrosoftRoot2011, sizeof(CiMicrosoftRoot2011)))
        goto Exit;
    if (mbedtls_x509_crt_check_key_usage(&Chain, MBEDTLS_X509_KU_DIGITAL_SIGNATURE) || !mbedtls_x509_crt_has_ext_type(&Chain, MBEDTLS_X509_EXT_EXTENDED_KEY_USAGE) || mbedtls_x509_crt_check_extended_key_usage(&Chain, Eku, strlen(Eku)))
        goto Exit;
    if (!Timestamp && !CiMicrosoftPublisher(&Chain))
        goto Exit;
    if (*Checks > CI_MAX_RSA_CHECKS - CI_SIGNER_RSA_CHECKS)
        goto Exit;
    Status = mbedtls_x509_crt_verify_with_profile(&Chain, &Roots, NULL, &Profile, NULL, &Flags, CiCheckCertificate, &Path);
    /* A chain that is too long ends without a call for any of its certificates */
    *Checks += Path.Count ? 2 * Path.Count + 1 : CI_SIGNER_RSA_CHECKS;
    if (Status)
        goto Exit;
    if (mbedtls_pk_verify(&Chain.pk, Signed->DigestType, Digest, 0, Signed->Signature.Data, Signed->Signature.Size))
        goto Exit;
    Result = 1;
Exit:
    mbedtls_x509_crt_free(&Chain);
    mbedtls_x509_crt_free(&Roots);
    return Result;
}

static int
CiVerifyTimestamp(CI_SIGNED_DATA *Signed, uint64_t Now, uint64_t *SigningTime, unsigned int *Checks)
{
    CI_SIGNED_DATA Timestamp;
    CI_DER Attribute, Sequence, Value, Hash;
    CI_CURSOR Cursor, Inner;
    mbedtls_md_type_t Type;
    mbedtls_x509_time Time;
    unsigned char Digest[64];
    unsigned int Index, Fields[6] = {0};
    static const unsigned int Digits[] = {4, 2, 2, 2, 2, 2};
    size_t Position = 0;

    if (!Signed->ExtraAttributes.Size)
        return 0;
    if (!CiFindAttribute(Signed->ExtraAttributes, CiMicrosoftTimestampOid, sizeof(CiMicrosoftTimestampOid) - 1, &Attribute) && !CiFindAttribute(Signed->ExtraAttributes, CiTimestampOid, sizeof(CiTimestampOid) - 1, &Attribute))
        return 0;
    if (Attribute.Tag != 0x30 || !CiParseSignedData(Attribute, CI_CONTENT_TIMESTAMP, CiSignerTimestamp, &Timestamp))
        return 0;
    Cursor = CiContents(Timestamp.Content);
    if (!CiReadDer(&Cursor, 0x30, &Sequence) || Cursor.Size)
        return 0;
    Cursor = CiContents(Sequence);
    if (!CiReadDer(&Cursor, 2, &Value) || Value.Size != 1 || Value.Data[0] != 1 || !CiReadDer(&Cursor, 6, &Value) || !CiReadDer(&Cursor, 0x30, &Sequence))
        return 0;
    Inner = CiContents(Sequence);
    if (!CiReadAlgorithm(&Inner, &Type) || !CiReadDer(&Inner, 4, &Hash) || Inner.Size || Hash.Size != mbedtls_md_get_size(mbedtls_md_info_from_type(Type)))
        return 0;
    if (!CiHash(Type, Signed->Signature.Data, Signed->Signature.Size, Digest) || memcmp(Hash.Data, Digest, Hash.Size))
        return 0;
    if (!CiReadDer(&Cursor, 2, &Value) || !CiReadDer(&Cursor, 0x18, &Value) || Value.Size < 15 || Value.Data[Value.Size - 1] != 'Z')
        return 0;
    for (Index = 0; Index < 6; ++Index)
    {
        unsigned int Digit;
        for (Digit = 0; Digit < Digits[Index]; ++Digit)
        {
            unsigned int Character = Value.Data[Position++];
            if (Character < '0' || Character > '9')
                return 0;
            Fields[Index] = Fields[Index] * 10 + Character - '0';
        }
    }
    if (Position != Value.Size - 1)
    {
        if (Value.Data[Position++] != '.' || Position == Value.Size - 1)
            return 0;
        while (Position < Value.Size - 1)
        {
            if (Value.Data[Position] < '0' || Value.Data[Position++] > '9')
                return 0;
        }
    }
    Time.year = Fields[0]; Time.mon = Fields[1]; Time.day = Fields[2];
    Time.hour = Fields[3]; Time.min = Fields[4]; Time.sec = Fields[5];
    *SigningTime = CiTime(&Time);
    if (!*SigningTime || *SigningTime > Now || Time.hour > 23 || Time.min > 59 || Time.sec > 59)
        return 0;
    return CiVerifySigner(&Timestamp, *SigningTime, CiSignerTimestamp, Checks);
}

static unsigned int
CiU16(const unsigned char *Bytes)
{
    return Bytes[0] | (unsigned int)Bytes[1] << 8;
}

static uint32_t
CiU32(const unsigned char *Bytes)
{
    return CiU16(Bytes) | (uint32_t)CiU16(Bytes + 2) << 16;
}

static int
CiHashRange(CI_READ_FILE Read, void *File, uint64_t Start, uint64_t End, mbedtls_md_context_t *Hash, unsigned char *Buffer)
{
    size_t Length;
    while (Start < End)
    {
        Length = End - Start > CI_HASH_BUFFER_SIZE ? CI_HASH_BUFFER_SIZE : (size_t)(End - Start);
        if (!Read(File, Start, Buffer, Length) || mbedtls_md_update(Hash, Buffer, Length))
            return 0;
        Start += Length;
    }
    return Start == End;
}

int
CiHashFile(CI_READ_FILE Read, void *Context, uint64_t Size, unsigned char Digest[32])
{
    mbedtls_md_context_t Hash;
    unsigned char *Buffer = CiAllocate(1, CI_HASH_BUFFER_SIZE);
    int Result = 0;

    if (!Buffer)
        return 0;
    mbedtls_md_init(&Hash);
    if (!mbedtls_md_setup(&Hash, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0) && !mbedtls_md_starts(&Hash) && CiHashRange(Read, Context, 0, Size, &Hash, Buffer) && !mbedtls_md_finish(&Hash, Digest))
        Result = 1;
    mbedtls_md_free(&Hash);
    CiFree(Buffer);
    return Result;
}

int
CiCatalogImage(CI_READ_FILE Read, void *Context, uint64_t Size, uint64_t *Extent, unsigned char Digest[32])
{
    unsigned char Header[264], *Buffer;
    uint32_t NtOffset, DirectoryOffset, CertificateOffset, CertificateSize;
    uint64_t End, ChecksumOffset, DirectoryEntry, Start;
    mbedtls_md_context_t Hash;
    size_t Length, Index;
    int Result = 0;

    if (Size < sizeof(Header) || !Read(Context, 0, Header, 64) || CiU16(Header) != 0x5a4d)
        return 0;
    NtOffset = CiU32(Header + 60);
    if (NtOffset > Size - sizeof(Header) || !Read(Context, NtOffset, Header, sizeof(Header)) || CiU32(Header) != 0x4550)
        return 0;
    if (CiU16(Header + 24) == 0x20b)
        DirectoryOffset = 24 + 112;
    else if (CiU16(Header + 24) == 0x10b)
        DirectoryOffset = 24 + 96;
    else
        return 0;
    if (CiU16(Header + 20) < DirectoryOffset - 24 + 40 || CiU32(Header + DirectoryOffset - 4) < 5)
        return 0;
    ChecksumOffset = (uint64_t)NtOffset + 24 + 64;
    DirectoryEntry = (uint64_t)NtOffset + DirectoryOffset + 32;
    CertificateOffset = CiU32(Header + DirectoryOffset + 32);
    CertificateSize = CiU32(Header + DirectoryOffset + 36);
    End = Size;
    if (CertificateSize && CertificateOffset <= Size && CertificateSize == Size - CertificateOffset)
        End = CertificateOffset;
    if (End < DirectoryEntry + 8)
        return 0;

    Buffer = CiAllocate(1, CI_HASH_BUFFER_SIZE);
    if (!Buffer)
        return 0;
    while (End > DirectoryEntry + 8)
    {
        Length = End - (DirectoryEntry + 8) > CI_HASH_BUFFER_SIZE ? CI_HASH_BUFFER_SIZE : (size_t)(End - (DirectoryEntry + 8));
        Start = End - Length;
        if (!Read(Context, Start, Buffer, Length))
            goto Exit;
        for (Index = Length; Index && !Buffer[Index - 1]; --Index)
            ;
        End = Start + Index;
        if (Index)
            break;
    }
    *Extent = End;
    if (!Digest)
    {
        Result = 1;
        goto Exit;
    }

    mbedtls_md_init(&Hash);
    if (!mbedtls_md_setup(&Hash, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0) && !mbedtls_md_starts(&Hash) &&
        CiHashRange(Read, Context, 0, ChecksumOffset, &Hash, Buffer) &&
        CiHashRange(Read, Context, ChecksumOffset + 4, DirectoryEntry, &Hash, Buffer) &&
        CiHashRange(Read, Context, DirectoryEntry + 8, End, &Hash, Buffer) && !mbedtls_md_finish(&Hash, Digest))
        Result = 1;
    mbedtls_md_free(&Hash);
Exit:
    CiFree(Buffer);
    return Result;
}

static int
CiHashImage(const CI_IMAGE *Image, mbedtls_md_type_t Type, unsigned char Digest[64])
{
    mbedtls_md_context_t Hash;
    uint32_t Index;
    int Result = 0;

    mbedtls_md_init(&Hash);
    if (!mbedtls_md_setup(&Hash, mbedtls_md_info_from_type(Type), 0) && !mbedtls_md_starts(&Hash) &&
        CiHashRange(Image->Read, Image->Context, 0, (uint64_t)Image->NtOffset + 24 + 64, &Hash, Image->Buffer) &&
        CiHashRange(Image->Read, Image->Context, (uint64_t)Image->NtOffset + 24 + 68, (uint64_t)Image->NtOffset + Image->DirectoryOffset + 32, &Hash, Image->Buffer) &&
        CiHashRange(Image->Read, Image->Context, (uint64_t)Image->NtOffset + Image->DirectoryOffset + 40, Image->HeaderSize, &Hash, Image->Buffer))
    {
        for (Index = 0; Index < Image->Count; ++Index)
        {
            if (!CiHashRange(Image->Read, Image->Context, Image->Sections[Index].Offset, (uint64_t)Image->Sections[Index].Offset + Image->Sections[Index].Size, &Hash, Image->Buffer))
                break;
        }
        if (Index == Image->Count && CiHashRange(Image->Read, Image->Context, Image->Sum, Image->CertificateOffset, &Hash, Image->Buffer) && !mbedtls_md_finish(&Hash, Digest))
            Result = 1;
    }
    mbedtls_md_free(&Hash);
    return Result;
}

static int
CiVerifyImageSignature(const CI_IMAGE *Image, CI_SIGNED_DATA *Signed, uint64_t Now, CI_SIGNER Signer, unsigned int *Checks)
{
    CI_DER Value, Sequence, ImageHash;
    CI_CURSOR Cursor, Inner;
    mbedtls_md_type_t ImageDigestType;
    unsigned char Digest[64];
    uint64_t SigningTime = Now;

    Cursor = CiContents(Signed->Content);
    if (!CiReadDer(&Cursor, 0x30, &Sequence))
        return 0;
    Inner = CiContents(Sequence);
    if (!CiReadDer(&Inner, 6, &Value) || !CI_OID_EQUAL(Value, CiSpcPeImageOid))
        return 0;
    if (!CiReadDer(&Cursor, 0x30, &Sequence) || Cursor.Size)
        return 0;
    Inner = CiContents(Sequence);
    if (!CiReadAnyDigest(&Inner, &ImageDigestType) || !CiSignerDigest(ImageDigestType, Signer) || !CiReadDer(&Inner, 4, &ImageHash) || Inner.Size || ImageHash.Size != mbedtls_md_get_size(mbedtls_md_info_from_type(ImageDigestType)))
        return 0;
    if (Signer == CiSignerTest || !CiVerifyTimestamp(Signed, Now, &SigningTime, Checks))
        SigningTime = Now;
    if (!CiVerifySigner(Signed, SigningTime, Signer, Checks))
        return 0;
    return CiHashImage(Image, ImageDigestType, Digest) && !memcmp(Digest, ImageHash.Data, ImageHash.Size);
}

static int
CiVerifyNestedSignatures(const CI_IMAGE *Image, const CI_SIGNED_DATA *Primary, uint64_t Now, CI_SIGNER Signer, unsigned int *Checks)
{
    CI_CURSOR Cursor = CiContents(Primary->ExtraAttributes), Inner, Values;
    CI_DER Sequence, Type, Set, Value;
    CI_SIGNED_DATA *Nested;
    unsigned int Count = 0;
    int Result = 0;

    if (!Cursor.Size)
        return 0;
    Nested = CiAllocate(1, sizeof(*Nested));
    if (!Nested)
        return 0;
    while (!Result && Cursor.Size && CiReadDer(&Cursor, 0x30, &Sequence))
    {
        Inner = CiContents(Sequence);
        if (!CiReadDer(&Inner, 6, &Type) || !CiReadDer(&Inner, 0x31, &Set) || Inner.Size)
            break;
        if (!CI_OID_EQUAL(Type, CiNestedSignatureOid))
            continue;
        Values = CiContents(Set);
        while (!Result && Values.Size && Count++ < CI_MAX_NESTED_SIGNATURES && CiReadDer(&Values, 0x30, &Value))
            Result = CiParseSignedData(Value, 0, Signer, Nested) && CiVerifyImageSignature(Image, Nested, Now, Signer, Checks);
    }
    CiFree(Nested);
    return Result;
}

/* The PE layout Authenticode hashes; for a digest alone an unsigned image is hashed to its end. */
static int
CiLoadImage(CI_READ_FILE Read, void *Context, uint64_t Size, int DigestOnly, CI_IMAGE *Image, uint32_t *CertificateSize)
{
    unsigned char Header[264], Section[40];
    uint32_t OptionalSize, Index, Other;
    uint64_t SectionTable, PreviousEnd;
    CI_SECTION Swap;

    memset(Image, 0, sizeof(*Image));
    Image->Read = Read;
    Image->Context = Context;
    *CertificateSize = 0;
    if (Size < sizeof(Header) || !Read(Context, 0, Header, 64) || CiU16(Header) != 0x5a4d)
        return 0;
    Image->NtOffset = CiU32(Header + 60);
    if (Image->NtOffset > Size - sizeof(Header) || !Read(Context, Image->NtOffset, Header, sizeof(Header)) || CiU32(Header) != 0x4550)
        return 0;
    Image->Count = CiU16(Header + 6);
    OptionalSize = CiU16(Header + 20);
    if (!Image->Count || Image->Count > CI_MAX_SECTIONS)
        return 0;
    if (CiU16(Header + 24) == 0x20b)
        Image->DirectoryOffset = 24 + 112;
    else if (CiU16(Header + 24) == 0x10b)
        Image->DirectoryOffset = 24 + 96;
    else
        return 0;
    if (OptionalSize < Image->DirectoryOffset - 24 + 40 || CiU32(Header + Image->DirectoryOffset - 4) < 5)
        return 0;
    Image->HeaderSize = CiU32(Header + 24 + 60);
    Image->CertificateOffset = CiU32(Header + Image->DirectoryOffset + 32);
    *CertificateSize = CiU32(Header + Image->DirectoryOffset + 36);
    if (!*CertificateSize && DigestOnly)
    {
        if (Size > 0xffffffffULL)
            return 0;
        Image->CertificateOffset = (uint32_t)Size;
    }
    else if (*CertificateSize < 8 || (!DigestOnly && *CertificateSize > CI_MAX_CERTIFICATE_BYTES) || Image->CertificateOffset > Size || *CertificateSize != Size - Image->CertificateOffset || (Image->CertificateOffset & 7))
    {
        return 0;
    }
    SectionTable = (uint64_t)Image->NtOffset + 24 + OptionalSize;
    if (Image->HeaderSize > Image->CertificateOffset || SectionTable + Image->Count * 40 > Image->HeaderSize)
        return 0;
    PreviousEnd = Image->HeaderSize;
    Image->Sum = Image->HeaderSize;
    for (Index = 0; Index < Image->Count; ++Index)
    {
        if (!Read(Context, SectionTable + Index * 40, Section, sizeof(Section)))
            return 0;
        Image->Sections[Index].Size = CiU32(Section + 16);
        Image->Sections[Index].Offset = CiU32(Section + 20);
        Image->Sum += Image->Sections[Index].Size;
    }
    for (Index = 1; Index < Image->Count; ++Index)
    {
        Swap = Image->Sections[Index];
        Other = Index;
        while (Other && Image->Sections[Other - 1].Offset > Swap.Offset)
        {
            Image->Sections[Other] = Image->Sections[Other - 1];
            --Other;
        }
        Image->Sections[Other] = Swap;
    }
    for (Index = 0; Index < Image->Count; ++Index)
    {
        if (!Image->Sections[Index].Size)
            continue;
        if (Image->Sections[Index].Offset < PreviousEnd || Image->Sections[Index].Offset > Image->CertificateOffset || Image->Sections[Index].Size > Image->CertificateOffset - Image->Sections[Index].Offset)
            return 0;
        PreviousEnd = (uint64_t)Image->Sections[Index].Offset + Image->Sections[Index].Size;
    }
    return Image->Sum <= Image->CertificateOffset;
}

int
CiImageDigest(CI_READ_FILE Read, void *Context, uint64_t Size, int Sha1, unsigned char Digest[64])
{
    uint32_t CertificateSize;
    CI_IMAGE Image;
    int Result;

    if (!CiLoadImage(Read, Context, Size, 1, &Image, &CertificateSize))
        return 0;
    Image.Buffer = CiAllocate(1, CI_HASH_BUFFER_SIZE);
    if (!Image.Buffer)
        return 0;
    Result = CiHashImage(&Image, Sha1 ? MBEDTLS_MD_SHA1 : MBEDTLS_MD_SHA256, Digest);
    CiFree(Image.Buffer);
    return Result;
}

static int
CiMemberDigest(CI_DER Attributes, mbedtls_md_type_t *Type, CI_DER *Digest)
{
    CI_DER Indirect, Sequence, Value, Algorithm, Oid;
    CI_CURSOR Cursor, Inner;
    mbedtls_asn1_buf Buffer;

    if (!CiFindAttribute(Attributes, CiSpcIndirectDataOid, sizeof(CiSpcIndirectDataOid) - 1, &Indirect) || Indirect.Tag != 0x30)
        return 0;
    Cursor = CiContents(Indirect);
    if (!CiReadDer(&Cursor, 0x30, &Sequence))
        return 0;
    Inner = CiContents(Sequence);
    if (!CiReadDer(&Inner, 6, &Value) || !CI_OID_EQUAL(Value, CiSpcPeImageOid))
        return 0;
    if (!CiReadDer(&Cursor, 0x30, &Sequence) || Cursor.Size)
        return 0;
    Inner = CiContents(Sequence);
    if (!CiReadDer(&Inner, 0x30, &Algorithm) || !CiReadDer(&Inner, 4, Digest) || Inner.Size)
        return 0;
    Cursor = CiContents(Algorithm);
    if (!CiReadDer(&Cursor, 6, &Oid))
        return 0;
    Buffer.tag = 6;
    Buffer.p = (unsigned char *)Oid.Data;
    Buffer.len = Oid.Size;
    if (mbedtls_oid_get_md_alg(&Buffer, Type) || (*Type != MBEDTLS_MD_SHA1 && *Type != MBEDTLS_MD_SHA256))
        return 0;
    return Digest->Size == mbedtls_md_get_size(mbedtls_md_info_from_type(*Type));
}

static int
CiCatalogMember(CI_DER List, const unsigned char Sha256[32], const unsigned char Sha1[20])
{
    CI_CURSOR Cursor = CiContents(List), Subjects, Subject;
    CI_DER Value, Algorithm, Entry, Identifier, Attributes, Digest;
    mbedtls_md_type_t Type;

    if (Cursor.Size && Cursor.Data[0] == 2 && !CiReadDer(&Cursor, 2, &Value))
        return 0;
    if (!CiReadDer(&Cursor, 0x30, &Value))
        return 0;
    if (Cursor.Size && Cursor.Data[0] == 4 && !CiReadDer(&Cursor, 4, &Value))
        return 0;
    if (Cursor.Size && Cursor.Data[0] == 2 && !CiReadDer(&Cursor, 2, &Value))
        return 0;
    if (!CiReadDer(&Cursor, 0x17, &Value) && !CiReadDer(&Cursor, 0x18, &Value))
        return 0;
    if (Cursor.Size && (Cursor.Data[0] == 0x17 || Cursor.Data[0] == 0x18) && !CiReadDer(&Cursor, Cursor.Data[0], &Value))
        return 0;
    if (!CiReadDer(&Cursor, 0x30, &Algorithm) || !CiReadDer(&Cursor, 0x30, &Value))
        return 0;
    Subjects = CiContents(Value);
    while (Subjects.Size)
    {
        if (!CiReadDer(&Subjects, 0x30, &Entry))
            return 0;
        Subject = CiContents(Entry);
        if (!CiReadDer(&Subject, 4, &Identifier) || !Subject.Size || !CiReadDer(&Subject, 0x31, &Attributes))
            continue;
        if (!CiMemberDigest(Attributes, &Type, &Digest))
            continue;
        if (Type == MBEDTLS_MD_SHA256 ? !memcmp(Digest.Data, Sha256, 32) : !memcmp(Digest.Data, Sha1, 20))
            return 1;
    }
    return 0;
}

static int
CiSignedCatalogLists(const unsigned char *Catalog, size_t CatalogSize, const unsigned char Sha256[32], const unsigned char Sha1[20], uint64_t Now, CI_SIGNER Signer, unsigned int *Checks)
{
    CI_CURSOR Cursor;
    CI_DER ContentInfo;
    CI_SIGNED_DATA *Signed;
    uint64_t SigningTime = Now;
    int Result = 0;

    Cursor.Data = Catalog;
    Cursor.Size = CatalogSize;
    if (!CiReadDer(&Cursor, 0x30, &ContentInfo))
        return 0;
    Signed = CiAllocate(1, sizeof(*Signed));
    if (!Signed)
        return 0;
    if (CiParseSignedData(ContentInfo, CI_CONTENT_CTL, Signer, Signed) && CiCatalogMember(Signed->Content, Sha256, Sha1))
    {
        if (Signer == CiSignerTest || !CiVerifyTimestamp(Signed, Now, &SigningTime, Checks))
            SigningTime = Now;
        Result = CiVerifySigner(Signed, SigningTime, Signer, Checks);
    }
    CiFree(Signed);
    return Result;
}

int
CiCatalogListsImage(const unsigned char *Catalog, size_t CatalogSize, const unsigned char Sha256[32], const unsigned char Sha1[20], uint64_t Now, unsigned int *Checks)
{
    return CiSignedCatalogLists(Catalog, CatalogSize, Sha256, Sha1, Now, CiSignerMicrosoft, Checks);
}

int
CiTestCatalogListsImage(const unsigned char *Catalog, size_t CatalogSize, const unsigned char Sha256[32], const unsigned char Sha1[20], uint64_t Now, unsigned int *Checks)
{
    return CiSignedCatalogLists(Catalog, CatalogSize, Sha256, Sha1, Now, CiSignerTest, Checks);
}

static int
CiVerifyImage(CI_READ_FILE Read, void *Context, uint64_t Size, uint64_t Now, CI_SIGNER Signer)
{
    uint32_t CertificateSize;
    CI_IMAGE Image;
    unsigned char *Certificates = NULL;
    CI_SIGNED_DATA Signed;
    CI_DER ContentInfo;
    CI_CURSOR Cursor;
    unsigned int Checks = 0;
    int Result = 0;

    if (!CiLoadImage(Read, Context, Size, 0, &Image, &CertificateSize))
        return 0;
    Certificates = CiAllocate(1, CertificateSize);
    Image.Buffer = CiAllocate(1, CI_HASH_BUFFER_SIZE);
    if (!Certificates || !Image.Buffer || !Read(Context, Image.CertificateOffset, Certificates, CertificateSize))
        goto Exit;
    /* One PKCS#7 WIN_CERTIFICATE. Additional signature formats fail closed. */
    if (CiU32(Certificates) != CertificateSize || CiU16(Certificates + 4) != 0x200 || CiU16(Certificates + 6) != 2)
        goto Exit;
    Cursor.Data = Certificates + 8;
    Cursor.Size = CertificateSize - 8;
    if (!CiReadDer(&Cursor, 0x30, &ContentInfo))
        goto Exit;
    while (Cursor.Size)
    {
        if (*Cursor.Data++)
            goto Exit;
        --Cursor.Size;
    }
    if (!CiParseSignedData(ContentInfo, 0, Signer, &Signed))
        goto Exit;
    Result = CiVerifyImageSignature(&Image, &Signed, Now, Signer, &Checks) || CiVerifyNestedSignatures(&Image, &Signed, Now, Signer, &Checks);
Exit:
    CiFree(Certificates);
    CiFree(Image.Buffer);
    return Result;
}

int
CiVerifyMicrosoftImage(CI_READ_FILE Read, void *Context, uint64_t Size, uint64_t Now)
{
    return CiVerifyImage(Read, Context, Size, Now, CiSignerMicrosoft);
}

int
CiVerifyTestImage(CI_READ_FILE Read, void *Context, uint64_t Size, uint64_t Now)
{
    return CiVerifyImage(Read, Context, Size, Now, CiSignerTest);
}

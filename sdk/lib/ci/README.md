The process image-signing policy
================================

`SetProcessMitigationPolicy(ProcessSignaturePolicy)` enables verification when
the kernel creates a `SEC_IMAGE` section. Microsoft-only enforcement is permanent
for the process. A section created before enabling the policy remains usable;
data-file mappings are unaffected. The Win32 error for a rejected image is
`ERROR_INVALID_IMAGE_HASH` (577), corresponding to `STATUS_INVALID_IMAGE_HASH`.

Trust sources
-------------

* The kernel embeds SHA-256 hashes of the system DLLs produced by the same build.
  `catalog.py` regenerates this catalog when a system image changes. Matching is
  by complete file content, not by filename, directory, version resource or
  application identity. This supplies operating-system image trust for ReactOS's
  unsigned development builds.
* An external image needs a valid embedded Authenticode signature and a code
  signing certificate identifying Microsoft Corporation, with a chain to one of
  the Microsoft roots below. The PE digest, authenticated attributes, RSA
  signature, certificate chain, key usage and validity interval are checked.
  The signature may be the primary one or one nested in its unauthenticated
  attributes (`1.3.6.1.4.1.311.2.4.1`), where a driver binary signed by its
  vendor carries Microsoft's hardware compatibility signature.
  A SHA-1 primary signature is not trusted, but the signatures nested in it are
  still checked.
* An RFC 3161 timestamp can establish that the code signature was made during
  its certificate's validity interval. Its message imprint is bound to the code
  signature, and its own signer and chain are verified for timestamping usage.

* The certificate policies extension only narrows the policies a chain is valid
  for. Any policy is acceptable here (RFC 5280 6.1.1), so the extension may be
  critical. Every other critical extension the parser does not know is refused.

The existing Mbed TLS sources provide RSA, digest and X.509 operations. The
kernel configuration uses paged-pool allocation and no user-mode DLL imports.
The PE and SignedData readers are independently authored from the public
[PE format](https://learn.microsoft.com/en-us/windows/win32/debug/pe-format),
[Authenticode description](https://learn.microsoft.com/en-us/windows/win32/secbp/understanding-pe-signatures),
[RFC 5652](https://www.rfc-editor.org/rfc/rfc5652) and
[RFC 3161](https://www.rfc-editor.org/rfc/rfc3161).

Drivers
-------

On 64-bit systems the kernel applies the same check to every driver it loads,
and refuses a driver that does not pass it with `STATUS_INVALID_IMAGE_HASH`.
`catalog.py` lists the drivers of the build beside its system DLLs, so a rebuilt
driver needs the kernel built with it. The kernel loads the keyboard layouts the
same way, so they are listed too. Drivers of the kernel-mode tests are not.

`catalog-<architecture>.txt` lists images that no LiberNT build makes and that
have no signature it accepts. An architecture without this file has none. A line
has what `catalog.py --identity <file>` prints. As for the images of the build,
the size and the hash leave out the checksum, a signature and zeros at the end.
A malformed or repeated line stops the build. The list only has the three kernel
files of our test build of VirtualBox 7.2.24, which runs on amd64. Another build
of them needs new lines. Like every entry of the catalog, they also count for a
process with the Microsoft-only policy.

As on Windows, there are two ways to load an unsigned driver, and test signing
for a driver with a signature of its own:

* attach a kernel debugger. `HKLM\SYSTEM\CurrentControlSet\Control\CI`,
  `DebugFlags` 0x10, keeps the check although one is attached;
* start with `bcdedit /set {current} nointegritychecks on`.

Test signing
------------

`bcdedit /set {current} testsigning on`, or the switch in Settings > System >
Bootloader, off by default, makes the kernel accept drivers signed with a
certificate of the driver's author from the next start on. The rules were
measured on Windows 11 24H2 with the files `testsign.py` makes.

* The signature, or the catalog that lists the driver, must be intact and
  contain the signer's certificate. Every issuer that is included must have
  signed the certificate below it.
* A certificate that has an extended key usage list needs code signing in it.
* An issuer is the first certificate with its name, even when the key identifier
  points to another one. The first ten certificates of a chain are checked, and
  what is above them does not count.
* Every included certificate, in the chain or not, needs its basic fields with the
  right type and length. Otherwise the signature is invalid. What the fields hold
  counts only in the chain.
* An included issuer whose fields cannot be used makes the signature invalid,
  also when its key is of another kind than RSA. Only one whose own signature
  has an unknown algorithm counts as missing. A few answers differ from
  Windows, all for damaged files that no tool makes. Windows accepts an issuer
  with a broken extension, a damaged or empty issuer name, an empty outer
  algorithm or a field after its signature. It refuses a signature when a
  certificate outside the chain has a broken unique identifier.
* The keys have 1024 to 4096 bits, and the public exponents 2 to 63 bits. A
  signature whose chain needs another key is refused. The number of certificates
  has no limit of its own.
* It makes no difference whether the certificates are installed or complete,
  whether they are within their validity period, what the issuer may be used
  for, or whether the digests are SHA-1.
* An unsigned or changed driver stays refused.
* Secure Boot overrides the setting, and so does a state of Secure Boot that
  cannot be read. `bcdedit` does not refuse to change the setting then, as it
  does on Windows.

The result is not kept with the file, whose cached state only says whether
Microsoft signed it. A process with the Microsoft-only policy therefore still
refuses a file that was loaded as a test-signed driver.

The desktop does not show the "Test Mode" text of Windows.

Reported state
--------------

`SystemCodeIntegrityInformation` reports what is in force. It reports the check
as enabled only when the files of the boot images, which the loader brings in
unchecked, pass it as well.

Limits for the work
-------------------

A process can make the kernel check any file, and the file chooses its keys. The
time of one RSA check grows with the size of the key and of the public exponent.

* No key above 4096 bits and no public exponent above 63 bits is used. Windows 11
  has the same limits for test signatures. A certificate beyond them counts as
  missing.
* The primary signature and the first six nested in it are looked at, as on
  Windows 11.
* One image can cause at most 266 RSA checks: seven signatures, each with a
  signer and a timestamp, whose chains Mbed TLS follows for nine steps with two
  candidates each. All catalogs that list a driver share one such limit. The
  limit is never lower than what one file or catalog can need, so only a driver
  in several catalogs can reach it.
  Windows has no known limit for that. `t_signature_work.c` counts the checks.
* A test signature needs no timestamp, so 77 checks are the most there: seven
  signatures over the content and ten certificates each.

Root certificates
-----------------

The DER files and `roots.h` contain public certificates, not signing keys:

* [Microsoft Root Certificate Authority 2010](https://www.microsoft.com/pki/certs/MicRooCerAut_2010-06-23.crt):
  SHA-256 `df545bf919a2439c36983b54cdfc903dfa4f37d3996d8d84b4c31eec6f3c163e`.
* [Microsoft Root Certificate Authority 2011](https://www.microsoft.com/pki/certs/MicRooCerAut2011_2011_03_22.crt):
  SHA-256 `847df6a78497943f27fc72eb93f9a637320a02b561d0a91b09e87a7807ed7c61`.

Current boundary
----------------

Supported embedded signatures use one PKCS#7 WIN_CERTIFICATE, one signer,
RSA PKCS#1 v1.5, and SHA-256, SHA-384 or SHA-512. Certificate data is bounded to
1 MiB, and without test signing to 16 public-key certificates. Windows 11 also
accepts test signatures with more than 1 MiB of certificates. Unsupported formats are rejected.
Without test signing, a SHA-1 signature and a chain to the Microsoft Code
Verification Root are not supported, so a driver that carries only such a
signature is refused. Test signing also takes SHA-1, but no ECDSA signatures.
Online revocation, external Microsoft catalogs, legacy countersignatures,
Store signing levels and creation-time signing policies are not implemented.
Store-only audit returns `STATUS_NOT_SUPPORTED`. The process creation mitigation
options mask therefore does not advertise signature-policy creation support.

`modules/rostests/tests/imagesigning` exercises the runtime policy and its
kernel enforcement with the same binary and fixtures on Windows and ReactOS.
It requires an unsigned DLL, a Microsoft-signed DLL, and a copy of that signed
DLL with an executable-section byte changed. Fixture architecture must match
the test executable.

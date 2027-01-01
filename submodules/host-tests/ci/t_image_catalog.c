/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The kernel's image catalog takes the listed images, and a wrong list stops the build
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <hostcheck.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <libernt/ci.h>

#define A64 "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
#define B64 "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"

unsigned int HostChecks, HostCheckFailures;

static const char *Python, *Folder, *Driver;
static char Work[] = "/tmp/imagecatalogXXXXXX";
static char Text[65536];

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

static int
ReadImage(void *Context, uint64_t Offset, void *Buffer, size_t Length)
{
    return fseek(Context, Offset, SEEK_SET) == 0 && fread(Buffer, 1, Length, Context) == Length;
}

static const char *
Load(const char *Path)
{
    FILE *File = fopen(Path, "r");
    size_t Size = 0;

    if (File)
    {
        Size = fread(Text, 1, sizeof(Text) - 1, File);
        fclose(File);
    }
    Text[Size] = 0;
    return Text;
}

static void
Save(const char *Name, const char *Content)
{
    FILE *File = fopen(Name, "w");

    if (!File || fputs(Content, File) < 0 || fclose(File))
        exit(2);
}

/* Makes the catalog of the test driver and the images of a list, and returns the exit code */
static int
Generate(const char *List)
{
    char Command[4096];
    int Status;

    unlink("catalog.h");
    snprintf(Command, sizeof(Command), "'%s' -B '%s/catalog.py' images.txt catalog.h none.txt '%s' 2> errors.txt", Python, Folder, List);
    Status = system(Command);
    return WIFEXITED(Status) ? WEXITSTATUS(Status) : -1;
}

/* Whether the generated catalog has an entry, written as in the list */
static int
Has(const char *Line)
{
    char Entry[512];
    int Length = snprintf(Entry, sizeof(Entry), "    {%.*sULL, {", (int)strcspn(Line, " "), Line), i;
    const char *Hash = strchr(Line, ' ') + 1;

    for (i = 0; i < 64; i += 2)
        Length += snprintf(Entry + Length, sizeof(Entry) - Length, "%s0x%.2s", i ? ", " : "", Hash + i);
    snprintf(Entry + Length, sizeof(Entry) - Length, "}},\n");
    return strstr(Load("catalog.h"), Entry) != NULL;
}

static unsigned int
CountEntries(void)
{
    const char *Next = Load("catalog.h");
    unsigned int Count = 0;

    while ((Next = strstr(Next, "ULL, {")) != NULL)
        ++Count, ++Next;
    return Count;
}

static void
CheckIdentity(char *Line, size_t Size)
{
    char Command[4096];
    unsigned char Digest[32];
    uint64_t Extent = 0;
    FILE *File = fopen(Driver, "rb");
    int Length, i;

    if (!File || fseek(File, 0, SEEK_END))
        exit(2);
    HOST_CHECK(CiCatalogImage(ReadImage, File, ftell(File), &Extent, Digest));
    fclose(File);
    Length = snprintf(Line, Size, "%llu ", (unsigned long long)Extent);
    for (i = 0; i < 32; i++)
        Length += snprintf(Line + Length, Size - Length, "%02x", Digest[i]);
    snprintf(Line + Length, Size - Length, " unsigned.sys\n");

    snprintf(Command, sizeof(Command), "'%s' -B '%s/catalog.py' --identity '%s' > identity.txt 2> errors.txt", Python, Folder, Driver);
    HOST_CHECK(system(Command) == 0);
    HOST_CHECK_MSG(strcmp(Load("identity.txt"), Line) == 0, "the kernel identifies %s, the script %s", Line, Text);
}

static void
CheckLists(void)
{
    static const struct { const char *Case, *List; } Wrong[] =
    {
        { "no size", A64 " a.sys\n" },
        { "a size of zero", "0 " A64 " a.sys\n" },
        { "a size below the headers", "263 " A64 " a.sys\n" },
        { "a size of 4 GB", "4294967296 " A64 " a.sys\n" },
        { "a leading zero", "0264 " A64 " a.sys\n" },
        { "a hexadecimal size", "0x1000 " A64 " a.sys\n" },
        { "a negative size", "-4096 " A64 " a.sys\n" },
        { "a short hash", "4096 aaaa a.sys\n" },
        { "a long hash", "4096 " A64 "aa a.sys\n" },
        { "capital letters", "4096 " "AA" "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa a.sys\n" },
        { "no name", "4096 " A64 "\n" },
        { "a second name", "4096 " A64 " a.sys b.sys\n" },
        { "a space before", " 4096 " A64 " a.sys\n" },
        { "a repeated line", "4096 " A64 " a.sys\n4096 " A64 " a.sys\n" },
        { "a repeated image", "4096 " A64 " a.sys\n4096 " A64 " b.sys\n" },
        { "a repeated name", "4096 " A64 " a.sys\n4096 " B64 " A.SYS\n" },
        { "a wrong second line", "4096 " A64 " a.sys\nb.sys\n" },
    };
    unsigned int i;

    Save("list.txt", "# comment\n\n8192 " B64 " b.sys\n4096 " A64 " a.sys\n8192 " A64 " c.sys\n");
    HOST_CHECK(Generate("list.txt") == 0);
    HOST_CHECK_MSG(CountEntries() == 4, "%u entries", CountEntries());
    HOST_CHECK(Has("4096 " A64) && Has("8192 " A64) && Has("8192 " B64));
    HOST_CHECK_MSG(strstr(Load("catalog.h"), "{4096ULL") < strstr(Text, "{8192ULL, {0xaa") &&
                   strstr(Text, "{8192ULL, {0xaa") < strstr(Text, "{8192ULL, {0xbb"), "the entries are not sorted");

    for (i = 0; i < sizeof(Wrong) / sizeof(Wrong[0]); i++)
    {
        Save("list.txt", Wrong[i].List);
        HOST_CHECK_MSG(Generate("list.txt") != 0, "%s is accepted", Wrong[i].Case);
        HOST_CHECK_MSG(access("catalog.h", F_OK) != 0, "%s: there is a catalog", Wrong[i].Case);
        HOST_CHECK_MSG(strstr(Load("errors.txt"), "list.txt:") != NULL, "%s: the message does not name the line", Wrong[i].Case);
    }
}

static void
CheckVirtualBox(const char *Identity)
{
    static const char *const Names[] = { " VBoxSup.sys\n", " VMMR0.r0\n", " VBoxDDR0.r0\n" };
    char Path[4096], List[4096], *Line, *End;
    unsigned int i, Count = 0;

    snprintf(Path, sizeof(Path), "%s/catalog-amd64.txt", Folder);
    HOST_CHECK(Generate(Path) == 0);
    HOST_CHECK_MSG(CountEntries() == 4, "%u entries, expected the driver of the build and three listed files", CountEntries());
    HOST_CHECK(Has(Identity));
    snprintf(List, sizeof(List), "%s", Load(Path));
    for (i = 0; i < 3; i++)
        HOST_CHECK_MSG(strstr(List, Names[i]) != NULL, "%s is not listed", Names[i]);
    for (Line = List; (End = strchr(Line, '\n')) != NULL; Line = End + 1)
    {
        if (*Line == '#')
            continue;
        ++Count;
        HOST_CHECK_MSG(Has(Line), "not in the catalog: %.*s", (int)(End - Line), Line);
    }
    HOST_CHECK_MSG(Count == 3, "%u lines", Count);
}

int
main(int argc, char **argv)
{
    char Command[64], Identity[256];

    if (argc != 4)
        return 2;
    Python = argv[1];
    Folder = argv[2];
    Driver = argv[3];
    if (!mkdtemp(Work) || chdir(Work))
        return 2;
    Save("images.txt", Driver);
    Save("none.txt", "");
    CheckIdentity(Identity, sizeof(Identity));
    CheckLists();
    CheckVirtualBox(Identity);
    snprintf(Command, sizeof(Command), "rm -r %s", Work);
    if (chdir("/") || system(Command))
        return 2;
    return HOST_CHECK_DONE();
}

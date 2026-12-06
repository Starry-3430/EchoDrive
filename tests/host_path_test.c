/*
 * EchoDrive - host side unit test for the pure path layer.
 *
 * This runs on the Windows development machine:
 *   pwsh -File tests/run_host_tests.ps1
 *
 * It must stay platform neutral: <stdio.h>, <stdlib.h>, <string.h> only.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ed_path.h"

static int g_checks;
static int g_failures;

static void expect_norm(const char *in, const char *want)
{
    char out[ED_PATH_MAX];
    ed_status st;

    g_checks++;
    st = ed_path_normalize(in, out, sizeof out);
    if (st != ED_OK || strcmp(out, want) != 0) {
        g_failures++;
        printf("  FAIL  normalize(\"%s\") -> status=%s got=\"%s\" want=\"%s\"\n",
               in, ed_status_str(st), (st == ED_OK) ? out : "<none>", want);
        return;
    }
    printf("  ok    normalize(\"%s\") = \"%s\"\n", in, out);
}

static void expect_norm_status(const char *in, ed_status want)
{
    char out[ED_PATH_MAX];
    ed_status st = ed_path_normalize(in, out, sizeof out);

    g_checks++;
    if (st != want) {
        g_failures++;
        printf("  FAIL  normalize(\"%s\") status=%s want=%s\n",
               in, ed_status_str(st), ed_status_str(want));
        return;
    }
    printf("  ok    normalize(\"%s\") rejected with %s\n", in, ed_status_str(st));
}

static void expect_join(const char *base, const char *rel, const char *want)
{
    char out[ED_PATH_MAX];
    ed_status st;

    g_checks++;
    st = ed_path_join(base, rel, out, sizeof out);
    if (st != ED_OK || strcmp(out, want) != 0) {
        g_failures++;
        printf("  FAIL  join(\"%s\",\"%s\") -> status=%s got=\"%s\" want=\"%s\"\n",
               base, rel, ed_status_str(st), (st == ED_OK) ? out : "<none>", want);
        return;
    }
    printf("  ok    join(\"%s\",\"%s\") = \"%s\"\n", base, rel, out);
}

static void expect_join_status(const char *base, const char *rel, ed_status want)
{
    char out[ED_PATH_MAX];
    ed_status st = ed_path_join(base, rel, out, sizeof out);

    g_checks++;
    if (st != want) {
        g_failures++;
        printf("  FAIL  join(\"%s\",\"%s\") status=%s want=%s\n",
               base, rel, ed_status_str(st), ed_status_str(want));
        return;
    }
    printf("  ok    join(\"%s\",\"%s\") rejected with %s\n",
           base, rel, ed_status_str(st));
}

static void expect_under(const char *path, const char *root, int want)
{
    int got = ed_path_is_under(path, root);

    g_checks++;
    if (got != want) {
        g_failures++;
        printf("  FAIL  is_under(\"%s\",\"%s\") = %d want %d\n",
               path, root, got, want);
        return;
    }
    printf("  ok    is_under(\"%s\",\"%s\") = %d\n", path, root, got);
}

static void expect_basename(const char *path, const char *want)
{
    const char *got = ed_path_basename(path);

    g_checks++;
    if (strcmp(got, want) != 0) {
        g_failures++;
        printf("  FAIL  basename(\"%s\") = \"%s\" want \"%s\"\n", path, got, want);
        return;
    }
    printf("  ok    basename(\"%s\") = \"%s\"\n", path, got);
}

int main(void)
{
    printf("EchoDrive path layer host tests\n");
    printf("==============================\n\n");

    printf("[normalize]\n");
    expect_norm("a/b", "a/b");
    expect_norm("a//b", "a/b");
    expect_norm("a/./b", "a/b");
    expect_norm("a/b/", "a/b");
    expect_norm("a/b/..", "a");
    expect_norm("a/../b", "b");
    expect_norm("./a", "a");
    expect_norm(".", ".");
    expect_norm("/", "/");
    expect_norm("///", "/");
    expect_norm("/a/b/", "/a/b");
    expect_norm("/a/../../b", "/b");
    expect_norm("/..", "/");
    expect_norm("..", "..");
    expect_norm("../../x", "../../x");
    expect_norm("a/../../b", "../b");
    expect_norm("a/b/../../../c", "../c");
    expect_norm("/var/mobile/Media//EchoDrive/./Public", "/var/mobile/Media/EchoDrive/Public");
    expect_norm_status("", ED_ERR_INVALID);
    expect_norm_status(NULL, ED_ERR_INVALID);

    printf("\n[join]\n");
    expect_join("/srv/root", "a/b", "/srv/root/a/b");
    expect_join("/srv/root/", "a", "/srv/root/a");
    expect_join("/srv/root", "./a", "/srv/root/a");
    expect_join("/", "a", "/a");
    expect_join_status("/srv/root", "/etc/passwd", ED_ERR_INVALID);
    expect_join_status("/srv/root", "", ED_ERR_INVALID);

    /*
     * join() alone cannot reject "../../etc/passwd": lexically it is a valid
     * relative path. Confinement is the second step, the same two-step check
     * ed_fs_resolve_under() performs before touching the filesystem.
     */
    printf("\n[join + is_under = confinement]\n");
    {
        char out[ED_PATH_MAX];
        ed_status st = ed_path_join("/srv/root", "../../etc/passwd", out, sizeof out);

        g_checks++;
        if (st != ED_OK) {
            g_failures++;
            printf("  FAIL  join escape status=%s want OK\n", ed_status_str(st));
        } else if (ed_path_is_under(out, "/srv/root")) {
            g_failures++;
            printf("  FAIL  join escape produced \"%s\" which is_under accepted\n", out);
        } else {
            printf("  ok    join escape -> \"%s\", rejected by is_under\n", out);
        }
    }

    printf("\n[is_under]\n");
    expect_under("/srv/root/a", "/srv/root", 1);
    expect_under("/srv/root", "/srv/root", 1);
    expect_under("/srv/root/a/b", "/srv/root/", 1);
    expect_under("/srv/rootX", "/srv/root", 0);
    expect_under("/srv/other", "/srv/root", 0);
    expect_under("/", "/srv/root", 0);
    expect_under("/srv/root/../root/a", "/srv/root", 1);
    expect_under("/var/mobile/Media/EchoDriveX/P", "/var/mobile/Media/EchoDrive", 0);

    printf("\n[basename]\n");
    expect_basename("/a/b", "b");
    expect_basename("a", "a");
    expect_basename("/", "");
    expect_basename("/a/b/", "");
    expect_basename(NULL, "");

    printf("\n[buffer limits]\n");
    {
        char small[4];
        ed_status st = ed_path_normalize("/a/bcdef", small, sizeof small);

        g_checks++;
        if (st != ED_ERR_RANGE) {
            g_failures++;
            printf("  FAIL  normalize into 4-byte buffer -> %s want ERANGE\n",
                   ed_status_str(st));
        } else {
            printf("  ok    normalize into 4-byte buffer -> ERANGE\n");
        }
    }

    printf("\n==============================\n");
    printf("RESULT: %d checks, %d failed\n", g_checks, g_failures);
    return (g_failures == 0) ? 0 : 1;
}

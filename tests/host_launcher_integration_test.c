#include "host_args.h"
#include "host_paths.h"

#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define test_getcwd _getcwd
#else
#include <unistd.h>
#define test_getcwd getcwd
#endif

static int fails;

static int parse(char **av, int argc, SnesrecompHostArgs *out)
{
    char **v = av;
    return snesrecomp_host_args_parse(&argc, &v, out);
}

static void check(int ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", what);
        fails++;
    }
}

static int is_absolute(const char *path)
{
    if (!path) return 0;
    if (path[0] == '/' || path[0] == '\\') return 1;
    return path[0] && path[1] == ':';
}

static int ends_with(const char *text, const char *tail)
{
    size_t text_len = text ? strlen(text) : 0;
    size_t tail_len = strlen(tail);
    return text_len >= tail_len && strcmp(text + text_len - tail_len, tail) == 0;
}

int main(void)
{
    SnesrecompHostArgs args;
    char *argv[] = {
        "game", "--game", "game.sfc", "--data", "frontend-data",
        "--no-update-check", NULL
    };
    int argc = 6;
    char **av = argv;

    check(snesrecomp_host_args_parse(&argc, &av, &args), "frontend command line parses");
    check(is_absolute(args.rom) && ends_with(args.rom, "game.sfc"), "--game aliases --rom");
    check(is_absolute(args.data_dir) && ends_with(args.data_dir, "frontend-data"),
          "--data is kept and absolutized");
    check(args.no_update_check, "--no-update-check is accepted");
    check(argc == 1, "frontend options are consumed");

    char original_cwd[1024];
    check(test_getcwd(original_cwd, sizeof(original_cwd)) != NULL, "test cwd is readable");
    check(snesrecomp_anchor_to_data_dir("frontend-data"), "data directory anchors");
    char data_config[1024], user_cache[1024];
    check(snesrecomp_data_dir_path("config.ini", data_config, sizeof(data_config)) &&
          is_absolute(data_config) && ends_with(data_config, "config.ini"),
          "data file path is absolute inside the data directory");
    check(snesrecomp_user_dir_path("rom.cfg", user_cache, sizeof(user_cache)) &&
          is_absolute(user_cache) && ends_with(user_cache, "rom.cfg"),
          "frontend user files use the data directory");
    FILE *config = fopen("config.ini", "w");
    check(config != NULL, "relative settings write stays in the data directory");
    if (config) fclose(config);
    FILE *probe = fopen(data_config, "rb");
    check(probe != NULL, "relative settings file is the data config");
    if (probe) fclose(probe);
    check(chdir(original_cwd) == 0, "test cwd restores");

    {
        char *eq_argv[] = {"game", "--game=eq.sfc", "--data-dir=eq-data", "--play"};
        check(parse(eq_argv, 4, &args), "equals forms and --play parse");
        check(ends_with(args.rom, "eq.sfc"), "--game= aliases --rom");
        check(ends_with(args.data_dir, "eq-data"), "--data-dir= aliases --data");
        check(args.no_launcher, "--play boots straight into the game");
    }
    {
        char *spaced_argv[] = {"game", "--rom", "r.sfc", "--data-dir", "dd-data"};
        check(parse(spaced_argv, 5, &args), "spaced --rom/--data-dir parse");
        check(ends_with(args.data_dir, "dd-data"), "spaced --data-dir is kept");
    }
    {
        char *dup_rom[] = {"game", "--rom", "a.sfc", "--game", "b.sfc"};
        check(!parse(dup_rom, 5, &args), "duplicate ROM flags are rejected");
    }
    {
        char *dup_data[] = {"game", "--data", "one", "--data-dir", "two"};
        check(!parse(dup_data, 5, &args), "duplicate data flags are rejected");
    }
    {
        char *portable[] = {"game", "--portable"};
        check(parse(portable, 2, &args) && args.portable && !args.data_dir,
              "--portable alone is accepted without a data directory");
    }
    {
        char *portable_data[] = {"game", "--portable", "--data", "x"};
        check(!parse(portable_data, 4, &args),
              "--portable and --data are rejected together");
    }
    {
        char *two_roms[] = {"game", "pos.sfc", "--rom", "flag.sfc"};
        check(!parse(two_roms, 4, &args),
              "a flag and a different positional ROM are rejected");
    }
    {
        char *same_rom[] = {"game", "same.sfc", "--rom", "same.sfc"};
        check(parse(same_rom, 4, &args) && ends_with(args.rom, "same.sfc"),
              "the same ROM spelled flag and positional is accepted");
    }
    {
        char *empty_eq[] = {"game", "--rom="};
        check(!parse(empty_eq, 2, &args), "an empty equals value is rejected");
    }

    if (fails) return 1;
    puts("ok: launcher integration host args");
    return 0;
}

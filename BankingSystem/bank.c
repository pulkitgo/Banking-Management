#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

#define DATA_DIR "Customer"
#define TX_DIR  "Customer/transactions"

static int file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static void join_path(char *out, size_t n, const char *dir, const char *name) {
    if (snprintf(out, n, "%s/%s", dir, name) >= (int)n) {
        fprintf(stderr, "path too long\n");
        out[0] = '\0';
    }
}

int confirm_prompt(const char *msg) {
    char buf[8];
    printf("%s [y/N]: ", msg);
    if (!fgets(buf, sizeof(buf), stdin)) return 0;
    return (buf[0] == 'y' || buf[0] == 'Y');
}

int ensure_dirs(void) {
    struct stat st;
    if (stat(DATA_DIR, &st) != 0) {
        if (mkdir(DATA_DIR, 0755) != 0 && errno != EEXIST) {
            perror("mkdir data dir");
            return -1;
        }
    }
    if (stat(TX_DIR, &st) != 0) {
        if (mkdir(TX_DIR, 0755) != 0 && errno != EEXIST) {
            perror("mkdir tx dir");
            return -1;
        }
    }
    return 0;
}

int remove_client(const char *acct_in, int force) {
    char acct[256];
    if (strlen(acct_in) >= sizeof(acct)) {
        fprintf(stderr, "Account name too long\n");
        return 1;
    }
    strcpy(acct, acct_in);
    size_t len = strlen(acct);
    if (len > 4 && strcmp(acct + len - 4, ".dat") == 0) {
        acct[len - 4] = '\0';
    }

    char data_path[512];
    char tx_path[512];
    char data_file[512];
    char tx_file[512];

    join_path(data_file, sizeof(data_file), DATA_DIR, acct);
    strncat(data_file, ".dat", sizeof(data_file) - strlen(data_file) - 1);

    join_path(tx_file, sizeof(tx_file), TX_DIR, acct);
    strncat(tx_file, ".txt", sizeof(tx_file) - strlen(tx_file) - 1);
    join_path(data_path, sizeof(data_path), DATA_DIR, acct_in);
    join_path(tx_path, sizeof(tx_path), TX_DIR, acct_in);

    int found = 0;
    if (file_exists(data_file) || file_exists(data_path)) found = 1;
    if (file_exists(tx_file) || file_exists(tx_path)) found = 1;

    if (!found) {
        fprintf(stderr, "No account or transaction files found for '%s'\n", acct_in);
        return 1;
    }

    if (!force) {
        char msg[512];
        snprintf(msg, sizeof(msg), "Permanently delete account '%s' and its transactions?", acct);
        if (!confirm_prompt(msg)) {
            printf("Aborted by user.\n");
            return 2;
        }
    }

    int rc = 0;
    if (file_exists(data_file)) {
        if (unlink(data_file) != 0) {
            fprintf(stderr, "Failed to remove %s: %s\n", data_file, strerror(errno));
            rc = 3;
        } else {
            printf("Removed %s\n", data_file);
        }
    }
    if (file_exists(data_path)) {
        if (unlink(data_path) != 0) {
            fprintf(stderr, "Failed to remove %s: %s\n", data_path, strerror(errno));
            rc = rc ? rc : 3;
        } else {
            printf("Removed %s\n", data_path);
        }
    }

    if (file_exists(tx_file)) {
        if (unlink(tx_file) != 0) {
            fprintf(stderr, "Failed to remove %s: %s\n", tx_file, strerror(errno));
            rc = rc ? rc : 4;
        } else {
            printf("Removed %s\n", tx_file);
        }
    }
    if (file_exists(tx_path)) {
        if (unlink(tx_path) != 0) {
            fprintf(stderr, "Failed to remove %s: %s\n", tx_path, strerror(errno));
            rc = rc ? rc : 4;
        } else {
            printf("Removed %s\n", tx_path);
        }
    }

    return rc;
}

void usage(const char *prog) {
    fprintf(stderr, "Usage: %s [-f] <account_number>\n", prog);
}

int main(int argc, char **argv) {
    int force = 0;
    const char *acct = NULL;

    if (argc < 2) {
        usage(argv[0]);
        return 1;
    }

    int idx = 1;
    if (strcmp(argv[idx], "-f") == 0) {
        force = 1;
        idx++;
        if (idx >= argc) {
            usage(argv[0]);
            return 1;
        }
    }

    acct = argv[idx];

    if (ensure_dirs() != 0) return 1;

    if (strchr(acct, '/') || strchr(acct, '\\')) {
        fprintf(stderr, "Invalid account name\n");
        return 1;
    }

    return remove_client(acct, force);
}

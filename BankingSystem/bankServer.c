#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <signal.h>
#include <errno.h>
#include <sys/stat.h>
#include <time.h>

#define PORT 9090
#define BACKLOG 10
#define BUFSIZE 2048
#define DATA_DIR "Customer"

static const char *TX_DIR = DATA_DIR "/transactions";
static const char *LOAN_DIR = DATA_DIR "/loans";

static int ensure_dir(const char *path) {
    struct stat st;
    if (stat(path, &st) == 0) return 0; 
    if (mkdir(path, 0755) == 0) return 0;
    return -1;
}

static void append_tx(unsigned long long number, const char *line) {
    char path[512];
    ensure_dir(TX_DIR);
    snprintf(path, sizeof(path), "%s/%llu.txt", TX_DIR, number);
    FILE *f = fopen(path, "a");
    if (!f) { fprintf(stderr, "append_tx: cannot open %s: %s\n", path, strerror(errno)); return; }
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    char timestr[64];
    strftime(timestr, sizeof(timestr), "%Y-%m-%d %H:%M:%S", tm);
    fprintf(f, "%s | %s\n", timestr, line);
    fclose(f);
}

static int send_line(FILE *f, const char *s) {
    if (!f) return -1;
    if (fprintf(f, "%s\n", s) < 0) return -1;
    if (fflush(f) == EOF) return -1;
    return 0;
}

static int read_line(FILE *f, char *buf, size_t sz) {
    if (!f) return -1;
    if (!fgets(buf, (int)sz, f)) return -1;
    size_t n = strlen(buf);
    if (n && buf[n-1] == '\n') buf[n-1] = '\0';
    return 0;
}

static void handle_client(int client_fd) {
    char buf[BUFSIZE];
    FILE *f = fdopen(client_fd, "r+");
    if (!f) { close(client_fd); return; }

    send_line(f, "OK Welcome to Simple C Bank");

    // simple state
    unsigned long long logged_number = 0;
    char userfile[256];
    char logged_pass[128] = {0};

    while (1) {
        if (read_line(f, buf, sizeof(buf)) < 0) break;
        // parse command
        char cmd[64];
        if (sscanf(buf, "%63s", cmd) != 1) continue;
        if (strcmp(cmd, "AUTH") == 0) {
            unsigned long long number; char pass[128];
            if (sscanf(buf + 4, "%llu %127s", &number, pass) < 2) { send_line(f, "ERR invalid auth"); continue; }
            snprintf(userfile, sizeof(userfile), DATA_DIR "/%llu.dat", number);
            // try open existing file
            FILE *uf = fopen(userfile, "r");
            if (uf) {
                // read stored password and balance
                char stored_pass[128] = {0};
                if (fgets(stored_pass, sizeof(stored_pass), uf)) {
                    char *p = strchr(stored_pass, '\n'); if (p) *p = '\0';
                }
                unsigned long long bal = 0;
                if (fscanf(uf, "%llu", &bal) != 1) bal = 0;
                fclose(uf);
                if (strcmp(stored_pass, pass) != 0) {
                    send_line(f, "ERR wrong password");
                    continue;
                }
                // success
                logged_number = number;
                strncpy(logged_pass, pass, sizeof(logged_pass)-1);
                send_line(f, "OK logged in");
            } else {
                // file doesn't exist: create account with this password and zero balance
                FILE *wf = fopen(userfile, "w");
                if (!wf) { send_line(f, "ERR cannot create account"); continue; }
                fprintf(wf, "%s\n0\n", pass);
                fclose(wf);
                logged_number = number;
                strncpy(logged_pass, pass, sizeof(logged_pass)-1);
                send_line(f, "OK account created");
            }
        }
        else if (strcmp(cmd, "CHECK") == 0) {
            if (!logged_number) { send_line(f, "ERR not authenticated"); continue; }
            unsigned long long bal = 0;
            FILE *uf = fopen(userfile, "r");
            if (uf) {
                char stored_pass[128] = {0};
                if (fgets(stored_pass, sizeof(stored_pass), uf)) { char *p = strchr(stored_pass, '\n'); if (p) *p = '\0'; }
                if (fscanf(uf, "%llu", &bal) != 1) bal = 0;
                fclose(uf);
            }
            snprintf(buf, sizeof(buf), "OK balance %llu", bal);
            send_line(f, buf);
        }
        else if (strcmp(cmd, "DEPOSIT") == 0) {
            unsigned long long amt=0;
            if (sscanf(buf+7, "%llu", &amt) != 1) { send_line(f, "ERR invalid amount"); continue; }
            if (!logged_number) { send_line(f, "ERR not authenticated"); continue; }
            unsigned long long bal = 0;
            // read existing password and balance
            char stored_pass[128] = {0};
            FILE *uf = fopen(userfile, "r"); if (uf) { if (fgets(stored_pass, sizeof(stored_pass), uf)) { char *p = strchr(stored_pass, '\n'); if (p) *p = '\0'; } if (fscanf(uf, "%llu", &bal) != 1) bal = 0; fclose(uf); }
            bal += amt;
            uf = fopen(userfile, "w"); if (!uf) { send_line(f, "ERR file"); continue; }
            const char *pw = logged_pass[0] ? logged_pass : stored_pass;
            fprintf(uf, "%s\n%llu\n", pw ? pw : "", bal); fclose(uf);
            snprintf(buf, sizeof(buf), "OK deposited %llu", bal);
            send_line(f, buf);
            // log transaction
            char txline[256]; snprintf(txline, sizeof(txline), "received %llu from %llu", amt, logged_number); append_tx(logged_number, txline);
        }
        else if (strcmp(cmd, "WITHDRAW") == 0) {
            unsigned long long amt=0; if (sscanf(buf+8, "%llu", &amt) != 1) { send_line(f, "ERR invalid amount"); continue; }
            if (!logged_number) { send_line(f, "ERR not authenticated"); continue; }
            unsigned long long bal = 0; char stored_pass[128] = {0}; FILE *uf = fopen(userfile, "r"); if (uf) { if (fgets(stored_pass, sizeof(stored_pass), uf)) { char *p = strchr(stored_pass, '\n'); if (p) *p = '\0'; } if (fscanf(uf, "%llu", &bal) != 1) bal = 0; fclose(uf); }
            if (bal < amt) { send_line(f, "ERR insufficient funds"); continue; }
            bal -= amt; uf = fopen(userfile, "w"); if (!uf) { send_line(f, "ERR file"); continue; } const char *pw = logged_pass[0] ? logged_pass : stored_pass; fprintf(uf, "%s\n%llu\n", pw ? pw : "", bal); fclose(uf);
            snprintf(buf, sizeof(buf), "OK withdrew %llu", bal); send_line(f, buf);
            char txline2[256]; snprintf(txline2, sizeof(txline2), "sent %llu to self", amt); append_tx(logged_number, txline2);
        }
        else if (strcmp(cmd, "TRANSFER") == 0) {
            unsigned long long to=0, amt=0; if (sscanf(buf+8, "%llu %llu", &to, &amt) != 2) { send_line(f, "ERR invalid args"); continue; }
            if (!logged_number) { send_line(f, "ERR not authenticated"); continue; }
            // read source
            unsigned long long bal = 0; char stored_pass[128] = {0}; FILE *uf = fopen(userfile, "r"); if (uf) { if (fgets(stored_pass, sizeof(stored_pass), uf)) { char *p = strchr(stored_pass, '\n'); if (p) *p = '\0'; } if (fscanf(uf, "%llu", &bal) != 1) bal = 0; fclose(uf); }
            if (bal < amt) { send_line(f, "ERR insufficient funds"); continue; }
            // target file must exist
            char tfile[256]; snprintf(tfile, sizeof(tfile), DATA_DIR "/%llu.dat", to);
            FILE *tf = fopen(tfile, "r"); if (!tf) { send_line(f, "ERR target not found"); continue; }
            char tpass[128] = {0}; unsigned long long tbal = 0; if (fgets(tpass, sizeof(tpass), tf)) { char *p = strchr(tpass, '\n'); if (p) *p = '\0'; } if (fscanf(tf, "%llu", &tbal) != 1) tbal = 0; fclose(tf);
            // update balances
            bal -= amt; tbal += amt;
            uf = fopen(userfile, "w"); if (!uf) { send_line(f, "ERR file"); continue; } const char *pw = logged_pass[0] ? logged_pass : stored_pass; fprintf(uf, "%s\n%llu\n", pw ? pw : "", bal); fclose(uf);
            tf = fopen(tfile, "w"); if (tf) { fprintf(tf, "%s\n%llu\n", tpass, tbal); fclose(tf); }
            send_line(f, "OK transferred");
            // log both sides
            char txs[256]; snprintf(txs, sizeof(txs), "sent %llu to %llu", amt, to); append_tx(logged_number, txs);
            char txr[256]; snprintf(txr, sizeof(txr), "received %llu from %llu", amt, logged_number); append_tx(to, txr);
        }
        else if (strcmp(cmd, "HISTORY") == 0) {
            if (!logged_number) { send_line(f, "ERR not authenticated"); continue; }
            // stream history lines
            char path[512]; snprintf(path, sizeof(path), "%s/%llu.txt", TX_DIR, logged_number);
            FILE *hf = fopen(path, "r");
            if (!hf) { send_line(f, "OK No history"); send_line(f, "."); continue; }
            send_line(f, "OK History follows");
            char linebuf[1024];
            while (fgets(linebuf, sizeof(linebuf), hf)) {
                char *p = strchr(linebuf, '\n'); if (p) *p = '\0';
                send_line(f, linebuf);
            }
            fclose(hf);
            send_line(f, ".");
        }
            else if (strcmp(cmd, "LOAN") == 0) {
                unsigned long long amt = 0; if (sscanf(buf+4, "%llu", &amt) != 1) { send_line(f, "ERR invalid amount"); continue; }
                if (!logged_number) { send_line(f, "ERR not authenticated"); continue; }
                if (amt == 0) { send_line(f, "ERR amount must be > 0"); continue; }
                /* read balance */
                unsigned long long bal = 0; char stored_pass[128] = {0}; FILE *uf = fopen(userfile, "r"); if (uf) { if (fgets(stored_pass, sizeof(stored_pass), uf)) { char *p = strchr(stored_pass, '\n'); if (p) *p = '\0'; } if (fscanf(uf, "%llu", &bal) != 1) bal = 0; fclose(uf); }
                /* increase balance by loan amount */
                bal += amt;
                uf = fopen(userfile, "w"); if (!uf) { send_line(f, "ERR file"); continue; } const char *pw = logged_pass[0] ? logged_pass : stored_pass; fprintf(uf, "%s\n%llu\n", pw ? pw : "", bal); fclose(uf);
                /* ensure loan dir and append loan record */
                ensure_dir(LOAN_DIR);
                char loanpath[512]; snprintf(loanpath, sizeof(loanpath), "%s/%llu.loan", LOAN_DIR, logged_number);
                FILE *lf = fopen(loanpath, "a"); if (lf) { time_t t = time(NULL); char timestr[64]; struct tm *tm = localtime(&t); strftime(timestr, sizeof(timestr), "%Y-%m-%d %H:%M:%S", tm); fprintf(lf, "%s | loan %llu\n", timestr, amt); fclose(lf); }
                /* transaction log */
                char txl[256]; snprintf(txl, sizeof(txl), "loan %llu received", amt); append_tx(logged_number, txl);
                snprintf(buf, sizeof(buf), "OK loan granted %llu balance %llu", amt, bal); send_line(f, buf);
            }
        else if (strcmp(cmd, "LOGOUT") == 0) {
            logged_number = 0; send_line(f, "OK logged out");
        }
        else if (strcmp(cmd, "EXIT") == 0) {
            send_line(f, "OK bye"); break;
        }
        else {
            send_line(f, "ERR unknown command");
        }
    }

    fclose(f);
}

int main(void) {
    if (ensure_dir(DATA_DIR) < 0) { perror("ensure_dir"); return 1; }
    if (ensure_dir(TX_DIR) < 0) { perror("ensure_tx_dir"); return 1; }
    signal(SIGCHLD, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);

    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) { perror("socket"); return 1; }
    int opt = 1; setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in addr; memset(&addr,0,sizeof(addr));
    addr.sin_family = AF_INET; addr.sin_port = htons(PORT); addr.sin_addr.s_addr = INADDR_ANY;
    if (bind(sockfd, (struct sockaddr*)&addr, sizeof(addr)) < 0) { perror("bind"); close(sockfd); return 1; }
    if (listen(sockfd, BACKLOG) < 0) { perror("listen"); close(sockfd); return 1; }
    printf("Bank server listening on port %d\n", PORT);
    while (1) {
        struct sockaddr_in cli; socklen_t clilen = sizeof(cli);
        int client_fd = accept(sockfd, (struct sockaddr*)&cli, &clilen);
        if (client_fd < 0) { if (errno==EINTR) continue; perror("accept"); break; }
        pid_t pid = fork();
        if (pid < 0) { perror("fork"); close(client_fd); continue; }
        if (pid == 0) {
            close(sockfd);
            handle_client(client_fd);
            exit(0);
        } else {
            close(client_fd);
        }
    }
    close(sockfd);
    return 0;
}

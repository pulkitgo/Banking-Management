#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define SERVER_ADDR "127.0.0.1"
#define SERVER_PORT 9090
#define BUFSIZE 1024

static ssize_t send_all_fd(FILE *out, const char *s) {
    if (!out) return -1;
    if (fputs(s, out) == EOF) return -1;
    if (fflush(out) == EOF) return -1;
    return strlen(s);
}

static int read_line_fd(FILE *in, char *buf, size_t sz) {
    if (!in) return -1;
    if (!fgets(buf, (int)sz, in)) return -1;
    size_t n = strlen(buf);
    if (n > 0 && buf[n-1] == '\n') buf[n-1] = '\0';
    return 0;
}

void interactive(FILE *sockf) {
    char line[BUFSIZE];
    char reply[BUFSIZE];
    // login
    while (1) {
        unsigned long long number;
        char pass[64];
        printf("Enter your mobile number: ");
        if (scanf("%llu", &number) != 1) { printf("invalid number\n"); while (getchar()!='\n'); continue; }
        while (getchar()!='\n');
        printf("Enter your password: ");
        if (!fgets(pass, sizeof(pass), stdin)) return; // EOF
        char *p = strchr(pass, '\n'); if (p) *p = '\0';
        snprintf(line, sizeof(line), "AUTH %llu %s\n", number, pass);
        if (send_all_fd(sockf, line) < 0) { perror("send"); return; }
        if (read_line_fd(sockf, reply, sizeof(reply)) < 0) { printf("server closed\n"); return; }
        if (strncmp(reply, "OK", 2) == 0) break;
        printf("Server: %s\n", reply);
    }

    // operations loop
    for (;;) {
        printf("\nChoose operation:\n");
    printf("1. Check balance\n2. Deposit\n3. Withdraw\n4. Transfer\n5. History\n6. Logout\n7. Exit\n8. Request Loan\n");
        printf("Choice: ");
        int choice;
        if (scanf("%d", &choice) != 1) { printf("invalid\n"); while (getchar()!='\n'); continue; }
        while (getchar()!='\n');
        if (choice == 1) {
            snprintf(line, sizeof(line), "CHECK\n"); send_all_fd(sockf, line);
            if (read_line_fd(sockf, reply, sizeof(reply)) < 0) break;
            printf("%s\n", reply);
        } else if (choice == 2) {
            unsigned long long amt;
            printf("Amount to deposit: "); if (scanf("%llu", &amt)!=1) { while(getchar()!='\n'); continue; }
            while (getchar()!='\n');
            snprintf(line, sizeof(line), "DEPOSIT %llu\n", amt); send_all_fd(sockf, line);
            if (read_line_fd(sockf, reply, sizeof(reply))<0) break; printf("%s\n", reply);
        } else if (choice == 3) {
            unsigned long long amt; printf("Amount to withdraw: "); if (scanf("%llu", &amt)!=1) { while(getchar()!='\n'); continue; } while(getchar()!='\n');
            snprintf(line, sizeof(line), "WITHDRAW %llu\n", amt); send_all_fd(sockf, line);
            if (read_line_fd(sockf, reply, sizeof(reply))<0) break; printf("%s\n", reply);
        } else if (choice == 4) {
            unsigned long long to, amt; printf("Target number: "); if (scanf("%llu", &to)!=1) { while(getchar()!='\n'); continue; } while(getchar()!='\n');
            printf("Amount: "); if (scanf("%llu", &amt)!=1) { while(getchar()!='\n'); continue; } while(getchar()!='\n');
            snprintf(line, sizeof(line), "TRANSFER %llu %llu\n", to, amt); send_all_fd(sockf, line);
            if (read_line_fd(sockf, reply, sizeof(reply))<0) break; printf("%s\n", reply);
        } else if (choice == 5) {
            snprintf(line, sizeof(line), "HISTORY\n"); send_all_fd(sockf, line);
            // read multiline until a single dot
            while (1) {
                if (read_line_fd(sockf, reply, sizeof(reply))<0) goto out;
                if (strcmp(reply, ".") == 0) break;
                printf("%s\n", reply);
            }
        } else if (choice == 6) {
            snprintf(line, sizeof(line), "LOGOUT\n"); send_all_fd(sockf, line);
            if (read_line_fd(sockf, reply, sizeof(reply))<0) break; printf("%s\n", reply); break;
        } else if (choice == 7) {
            snprintf(line, sizeof(line), "EXIT\n"); send_all_fd(sockf, line);
            if (read_line_fd(sockf, reply, sizeof(reply))<0) break; printf("%s\n", reply); goto out;
        } else if (choice == 8) {
            unsigned long long amt;
            printf("Loan amount: "); if (scanf("%llu", &amt)!=1) { while(getchar()!='\n'); continue; } while(getchar()!='\n');
            snprintf(line, sizeof(line), "LOAN %llu\n", amt); send_all_fd(sockf, line);
            if (read_line_fd(sockf, reply, sizeof(reply))<0) break; printf("%s\n", reply);
        } else {
            printf("Invalid choice\n");
        }
    }
out:
    return;
}

int main(void) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) { perror("socket"); return 1; }
    struct sockaddr_in srv; memset(&srv, 0, sizeof(srv));
    srv.sin_family = AF_INET; srv.sin_port = htons(SERVER_PORT);
    if (inet_pton(AF_INET, SERVER_ADDR, &srv.sin_addr) != 1) { perror("inet_pton"); close(sock); return 1; }
    if (connect(sock, (struct sockaddr*)&srv, sizeof(srv)) < 0) { perror("connect"); close(sock); return 1; }
    FILE *sockf = fdopen(sock, "r+");
    if (!sockf) { perror("fdopen"); close(sock); return 1; }
    // read welcome
    char buf[BUFSIZE]; if (fgets(buf, sizeof(buf), sockf)) { printf("%s", buf); }
    interactive(sockf);
    fclose(sockf);
    return 0;
}
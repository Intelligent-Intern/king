/* Exercise the exact TLS implementation used by the LSQUIC build. */
#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/resource.h>

static uint64_t client_bytes, server_bytes;

static int handshake(const char *cert, const char *key, int client_hybrid,
                     int server_hybrid, int server_required, uint16_t *group)
{
    const uint16_t classical[] = {SSL_GROUP_X25519, SSL_GROUP_SECP256R1};
    const uint16_t preferred[] = {SSL_GROUP_X25519_MLKEM768, SSL_GROUP_X25519, SSL_GROUP_SECP256R1};
    const uint16_t required[] = {SSL_GROUP_X25519_MLKEM768};
    SSL_CTX *cc = SSL_CTX_new(TLS_method()), *sc = SSL_CTX_new(TLS_method());
    SSL *client = NULL, *server = NULL;
    BIO *a = NULL, *b = NULL;
    int result = 0, cd = 0, sd = 0;
    if (!cc || !sc || !SSL_CTX_set_min_proto_version(cc, TLS1_3_VERSION) ||
        !SSL_CTX_set_min_proto_version(sc, TLS1_3_VERSION) ||
        !SSL_CTX_use_certificate_chain_file(sc, cert) ||
        !SSL_CTX_use_PrivateKey_file(sc, key, SSL_FILETYPE_PEM) ||
        !SSL_CTX_check_private_key(sc)) goto done;
    if (client_hybrid && !SSL_CTX_set1_group_ids(cc, preferred, 3)) goto done;
    if (server_hybrid && !SSL_CTX_set1_group_ids(sc, server_required ? required : preferred,
                                                   server_required ? 1 : 3)) goto done;
    if (client_hybrid == -1 && !SSL_CTX_set1_group_ids(cc, classical, 2)) goto done;
    client = SSL_new(cc); server = SSL_new(sc);
    if (!client || !server || !BIO_new_bio_pair(&a, 0, &b, 0)) goto done;
    SSL_set_bio(client, a, a); SSL_set_bio(server, b, b); a = NULL; b = NULL;
    SSL_set_connect_state(client); SSL_set_accept_state(server);
    for (int i = 0; i < 1000 && !(cd && sd); ++i) {
        if (!cd) {
            int r = SSL_do_handshake(client);
            if (r == 1) cd = 1;
            else { int e = SSL_get_error(client, r); if (e != SSL_ERROR_WANT_READ && e != SSL_ERROR_WANT_WRITE) goto done; }
        }
        if (!sd) {
            int r = SSL_do_handshake(server);
            if (r == 1) sd = 1;
            else { int e = SSL_get_error(server, r); if (e != SSL_ERROR_WANT_READ && e != SSL_ERROR_WANT_WRITE) goto done; }
        }
    }
    if (cd && sd && SSL_get_group_id(client) == SSL_get_group_id(server)) {
        *group = SSL_get_group_id(client);
        client_bytes = BIO_number_written(SSL_get_wbio(client));
        server_bytes = BIO_number_written(SSL_get_wbio(server));
        result = 1;
    }
done:
    BIO_free(a); BIO_free(b); SSL_free(client); SSL_free(server); SSL_CTX_free(cc); SSL_CTX_free(sc);
    ERR_clear_error();
    return result;
}
int main(int argc, char **argv)
{
    uint16_t group = 0;
    if (argc == 4 && strcmp(argv[3], "benchmark") == 0) {
        puts("mode,iteration,wall_ns,cpu_us,max_rss_kb,client_bytes,server_bytes");
        for (int i = 0; i < 100; i++) {
            for (int j = 0; j < 2; j++) {
                int mode = (i + j) % 2;
                struct timespec start, end;
                struct rusage before, after;
                clock_gettime(CLOCK_MONOTONIC, &start);
                getrusage(RUSAGE_SELF, &before);
                if (!handshake(argv[1], argv[2], mode, mode, 0, &group) ||
                    group != (mode ? SSL_GROUP_X25519_MLKEM768 : SSL_GROUP_X25519)) return 7;
                getrusage(RUSAGE_SELF, &after);
                clock_gettime(CLOCK_MONOTONIC, &end);
                long long wall = (end.tv_sec - start.tv_sec) * 1000000000LL + end.tv_nsec - start.tv_nsec;
                long long cpu = (after.ru_utime.tv_sec - before.ru_utime.tv_sec) * 1000000LL +
                    after.ru_utime.tv_usec - before.ru_utime.tv_usec +
                    (after.ru_stime.tv_sec - before.ru_stime.tv_sec) * 1000000LL +
                    after.ru_stime.tv_usec - before.ru_stime.tv_usec;
                printf("%s,%d,%lld,%lld,%ld,%llu,%llu\n", mode ? "hybrid" : "classical", i + 1, wall, cpu, after.ru_maxrss, (unsigned long long)client_bytes, (unsigned long long)server_bytes);
            }
        }
        return 0;
    }
    if (argc != 3) return 2;
    if (!handshake(argv[1], argv[2], 0, 0, 0, &group) || group != SSL_GROUP_X25519) return 3;
    printf("default: %s\n", SSL_get_group_name(group));
    if (!handshake(argv[1], argv[2], 1, 1, 0, &group) || group != SSL_GROUP_X25519_MLKEM768) return 4;
    printf("hybrid: %s\n", SSL_get_group_name(group));
    if (!handshake(argv[1], argv[2], -1, 1, 0, &group) || group != SSL_GROUP_X25519) return 5;
    printf("fallback: %s\n", SSL_get_group_name(group));
    if (handshake(argv[1], argv[2], -1, 1, 1, &group)) return 6;
    puts("required: classical peer rejected");
    return 0;
}

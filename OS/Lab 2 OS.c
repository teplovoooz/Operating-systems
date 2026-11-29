#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

static volatile sig_atomic_t was_sighup = 0;
static volatile sig_atomic_t stopping = 0;

static void handle_signal(int signum)
{
    if (signum == SIGHUP)
        was_sighup = 1;
    else if (signum == SIGINT)
        stopping = 1;
}

static int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL);
    if (flags == -1)
        return -1;

    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

static bool temporary_error(int error)
{
    return error == EINTR || error == EAGAIN || error == EWOULDBLOCK;
}

int main(void)
{
    const int port = 6767;
    int server_fd = -1;
    int client_fd = -1;
    int status = EXIT_FAILURE;

    sigset_t blocked_mask;
    sigset_t original_mask;
    sigset_t wait_mask;
    sigemptyset(&blocked_mask);
    sigaddset(&blocked_mask, SIGHUP);
    sigaddset(&blocked_mask, SIGINT);

    if (sigprocmask(SIG_BLOCK, &blocked_mask, &original_mask) == -1)
    {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    wait_mask = original_mask;
    sigdelset(&wait_mask, SIGHUP);
    sigdelset(&wait_mask, SIGINT);

    struct sigaction action = {0};
    action.sa_handler = handle_signal;
    action.sa_mask = blocked_mask;
    if (sigaction(SIGHUP, &action, NULL) == -1 ||
        sigaction(SIGINT, &action, NULL) == -1)
    {
        perror("sigaction");
        goto cleanup;
    }

    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1)
    {
        perror("socket");
        goto cleanup;
    }
    if (server_fd >= FD_SETSIZE)
    {
        fprintf(stderr, "Server fd exceeds fd_set capacity\n");
        goto cleanup;
    }
    if (set_nonblocking(server_fd) == -1)
    {
        perror("fcntl(server)");
        goto cleanup;
    }

    int reuse = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR,
                   &reuse, sizeof(reuse)) == -1)
    {
        perror("setsockopt");
        goto cleanup;
    }

    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(port);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) == -1)
    {
        perror("bind");
        goto cleanup;
    }
    if (listen(server_fd, 16) == -1)
    {
        perror("listen");
        goto cleanup;
    }

    printf("Listening on 127.0.0.1:%d, PID %ld\n", port, (long)getpid());
    fflush(stdout);

    while (!stopping)
    {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(server_fd, &read_fds);
        int max_fd = server_fd;

        if (client_fd != -1)
        {
            FD_SET(client_fd, &read_fds);
            if (client_fd > max_fd)
                max_fd = client_fd;
        }

        int ready = pselect(max_fd + 1, &read_fds, NULL, NULL, NULL, &wait_mask);
        int wait_error = 0;
        if (ready == -1)
            wait_error = errno;

        if (was_sighup)
        {
            was_sighup = 0;
            puts("SIGHUP received");
        }

        if (ready == -1 && wait_error != EINTR)
        {
            errno = wait_error;
            perror("pselect");
            goto cleanup;
        }

        if (stopping)
            break;

        if (ready > 0 && FD_ISSET(server_fd, &read_fds))
        {
            int new_fd = accept(server_fd, NULL, NULL);

            if (new_fd == -1)
            {
                if (!temporary_error(errno) && errno != ECONNABORTED)
                {
                    perror("accept");
                    goto cleanup;
                }
            }
            else
            {
                printf("New connection, fd %d\n", new_fd);

                if (client_fd != -1 || new_fd >= FD_SETSIZE)
                {
                    close(new_fd);
                    puts("New connection closed");
                }
                else if (set_nonblocking(new_fd) == -1)
                {
                    perror("fcntl(client)");
                    close(new_fd);
                }
                else
                {
                    client_fd = new_fd;
                }
            }
        }

        if (ready > 0 && client_fd != -1 && FD_ISSET(client_fd, &read_fds))
        {
            char buffer[4096];
            ssize_t received = recv(client_fd, buffer, sizeof(buffer), 0);

            if (received > 0)
            {
                printf("Received %zd bytes\n", received);
            }
            else if (received == 0 || !temporary_error(errno))
            {
                if (received == -1)
                    perror("recv");
                close(client_fd);
                client_fd = -1;
                puts("Client disconnected");
            }
        }

        fflush(stdout);
    }
    status = EXIT_SUCCESS;

cleanup:
    if (client_fd != -1)
        close(client_fd);
    if (server_fd != -1)
        close(server_fd);
    if (sigprocmask(SIG_SETMASK, &original_mask, NULL) == -1)
    {
        perror("sigprocmask restore");
        status = EXIT_FAILURE;
    }
    return status;
}

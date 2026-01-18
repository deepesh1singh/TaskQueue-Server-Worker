# =====================================
# Assignment 5 Submission
# Name: Deepesh singh
# Roll number: 22CS30020
# =====================================
# Makefile for Task Queue Server and Worker Client
# Assignment 5

CC = gcc
CFLAGS = -Wall -Wextra -g
RM = rm -f

all: server worker

server: server.c
	$(CC) $(CFLAGS) -o server server.c

worker: worker.c
	$(CC) $(CFLAGS) -o worker worker.c

clean:
	$(RM) server worker *.o

run-server: server
	./server tasks.txt

run-worker: worker
	./worker 127.0.0.1

.PHONY: all clean run-server run-worker
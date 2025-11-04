#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#define MAXLINE 80

typedef enum { SendFileName, Ack, SendFileData, EndOfFile } Operation;

// These pragmas are used to not pad the struct
#pragma pack(push, 1)
typedef struct {
  uint32_t operation;
  char data[MAXLINE];
  uint32_t size;
} Data;
#pragma pack(pop)

// Preparing data to be sent over the network
Data serialize_data(Data* data);
// Preparing data to be used in the program
Data deserialize_data(Data* data);

void handle_exit();
void handle_sigint(int sig);
void setup_signal_handler();

int listen_fd = -1, conn_fd = -1;

int main(int argc, char* argv[]) {
  atexit(handle_exit);
  setup_signal_handler();

  socklen_t conn_addr_len;
  struct sockaddr_in sock_addr, conn_addr;

  if (argc < 2) {
    fprintf(stderr, "Received %d arguments. Please enter port number!\n",
            argc - 1);
    exit(1);
  }
  in_port_t port = (in_port_t)strtol(argv[1], NULL, 10);
  if (errno == ERANGE) {
    fprintf(stderr, "invalid port number %s\n", argv[1]);
    exit(1);
  }

  /* Create listen socket */
  if((listen_fd = socket(AF_INET,SOCK_STREAM,0)) < 0){
    perror("socket");
    exit(1);
  }
  /* Bind sockaddr (IP, etc.) to listen socket */
  memset(&sock_addr,0,sizeof(sock_addr));
  sock_addr.sin_family = AF_INET;
  sock_addr.sin_addr.s_addr = htonl(INADDR_ANY);
  sock_addr.sin_port = htons(port);
  if(bind(listen_fd,(struct sockaddr*)&sock_addr,sizeof(sock_addr)) < 0){
    perror("bind");
    exit(1);
  }
  /* Listen to listen socket */
  if(listen(listen_fd,5) < 0){
    perror("listen");
    exit(1);
  }
  while (1) {
    puts("Waiting for connection");

    /* Accept connection request from clients */
    conn_addr_len = sizeof(conn_addr);
    if((conn_fd = accept(listen_fd,(struct sockaddr*)&conn_addr,*conn_addr_len)) < 0){
      perror("accept");
      continue;
    }
    puts("Connected!");

    // Handle client
    while (1) {
      /* Get filename from client */
      Data serialized_filename_data;
      puts("Waiting for data!");

      // ???
      ssize_t n_read_size = read(conn_fd,&serialized_filename_data,sizeof(Data));
      if(n_read_size <= 0){
        if(n_read_size == 0){
          printf("Client disconnected.\n");
        }
        else{
          perror("read filename");
        }
        break;
      }
      Data filename_data = deserialize_data(&serialized_filename_data);

      /* Print filename */
      if(filename_data.operation != SendFileName){
        fprintf(stderr,"Unexpected operation. Waiting for SendFileName.\n");
        break;
      }
      printf("Filename: %s\n", filename_data.data);

      /* Create a new file called <filename>_copy  */
      char new_filename[MAXLINE+10];
      snprintf(new_filename,sizeof(new_filename),"%s_copy",filename_data.data);
      int fd = open(new_filename,O_WRONLY | O_CREAT | O_TRUNC,0644);
      if(fd < 0){
        perror("open new file");
        break;
      }
      /* Send ack */
      Data ack_data;
      ack_data.operation = Ack;
      ack_data.size = 0;
      Data serialized_ack_data = serialize_data(&ack_data);

      // ???
      if(write(conn_fd,&serialized_ack_data,sizeof(Data)) < 0){
        perror("write ack");
        close(fd);
        break;
      }

      /* Receive data and save data to <filename> _copy */
      size_t total_chars_received = 0;
      int quit = 0;  // quit if n_read_size <= 0
      // If n_read_size == 0, print "Client disconnected."

      while (1) {
        Data serialized_data;
        // ???
        n_read_size = read(conn_fd,&serialize_data,sizeof(Data));
        if(n_read_size <= 0){
          if(n_read_size == 0){
            printf("Client disconnected unexpectedly.\n");
          }
          else{
            perror("read file data");
          }
          quit = 1;
          break;
        }
        Data data = deserialize_data(&serialized_data);

        // Check for operation.
        // If Eof, break
        // If SendFileData, write to file and add length of bytes of file to sum
        if (data.operation == EndOfFile) {
          break; // 파일 전송 완료
        }
        
        if (data.operation == SendFileData) {
          if (write(fd, data.data, data.size) < 0) {
              perror("write to file");
              quit = 1;
              break;
          }
          total_chars_received += data.size;
        } else {
          fprintf(stderr, "Unexpected operation received: %d\n", data.operation);
          quit = 1;
          break;
        }
      }

      /* Print numbers of bytes received. */
      printf("Received %ld bytes.\n", total_chars_received);
      close(fd);

      /* Break from loop once client quits */
      if (quit)
        break;
    }
    close(conn_fd);
    conn_fd = -1;
  }

  close(conn_fd);
  close(listen_fd);
  conn_fd = listen_fd = -1;

  return 0;
}

/* Helper functions */

void handle_sigint(int sig) {
  if (sig == SIGINT) {
    exit(0);
  }
}

void handle_exit() {
  if (listen_fd != -1) {
    close(listen_fd);
  }

  if (conn_fd != -1) {
    close(conn_fd);
  }
}

void setup_signal_handler() {
  struct sigaction act;
  act.sa_handler = handle_sigint;
  sigaction(SIGINT, &act, NULL);
}

// Preparing data to be sent over the network
Data serialize_data(Data* data) {
  Data serialized_data;
  serialized_data.operation = htonl((uint32_t)data->operation);
  serialized_data.size = htonl((uint32_t)data->size);
  memcpy(serialized_data.data, data->data, MAXLINE);
  return serialized_data;
}

// Preparing data to be used in the program
Data deserialize_data(Data* data) {
  Data deserialized_data;
  deserialized_data.operation = ntohl(data->operation);
  deserialized_data.size = ntohl(data->size);
  memcpy(deserialized_data.data, data->data, MAXLINE);
  return deserialized_data;
}
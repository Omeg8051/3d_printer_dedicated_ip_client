#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/socket.h>
#include <termios.h>
#include <signal.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <string.h>
#include <linux/ioctl.h>
#include <asm-generic/ioctls.h>
#include <errno.h>

#define CMD_HIST_LEN 256
int CMD_HIST_LEN_MASK;
#define CMD_MAX_LEN 128

char cmd_buffer[CMD_HIST_LEN][CMD_MAX_LEN];
int cmd_ptr = 0;
int cmd_ptr_hist = 0;
int cmd_cursor = 0;

char incomming_buffer[CMD_MAX_LEN];
int incomming_ptr;


#define PRINTER_ID_SUB_STR "inter ready, "
#define PRINTER_CHECK_T_OUT_MS 1000

#define PROG_ERR_NONE 0
#define PROG_ERR_NO_SOCKET -10
#define PROG_ERR_FAILED_CONNECT -11
#define PROG_ERR_FAILED_SET_NONBLK -12
#define PROG_ERR_NOT_A_PRINTER	-13
#define PROG_ERR_CONNECTION_CLOSED	-14


const char *ip_str = 0, *port_str = 0;
short port;

union sockad{
	struct sockaddr_in sock_in;
	struct sockaddr sock_addr;
};

int pipe_stat = 1;


struct termios old_term;
struct termios char_term;
union sockad server;
int printer_fd;

int status;


char wait_key(int fd,unsigned ms){
	char c;
	do{
		if(read(fd,&c,1) == 1){
			return c;
		} else {
			ms -= (ms > 0);
			usleep(1000);
		}
	}while(ms);
	return -1;
}

	
int fd_wait_untill(int fd,const char* target,unsigned long timeout_ms){
	const char *target_str = target;
	int status = timeout_ms;
	while(*target_str && status){
		char c;
		if(read(fd,&c,1) == 1){
			status = PRINTER_CHECK_T_OUT_MS;
			if(c == *target_str){
				target_str++;
			} else {
				target_str = PRINTER_ID_SUB_STR;
			}
			write(1,&c,1);
		} else {
			status--;
			usleep(1000);
		}
	}
	return -1 * (status >0);
}


void sig_pipe_hndl(int i){
	printf("Error Peer closed the connection <%d>\r\n",i); fflush(stdout);
	status = PROG_ERR_CONNECTION_CLOSED;
	pipe_stat = 0;
}

void sig_int_hndl(int i){
	printf("User key int <%d>\r\n",i); fflush(stdout);
	status = PROG_ERR_NONE;
	pipe_stat = 0;
}

extern int main(int argc, char const *argv[])
{
	CMD_HIST_LEN_MASK = 1;
	while(!((CMD_HIST_LEN_MASK<<1) & CMD_HIST_LEN)){
		CMD_HIST_LEN_MASK = (CMD_HIST_LEN_MASK<<1) | 1;
	}
	signal(SIGPIPE,(__sighandler_t)sig_pipe_hndl);
	signal(SIGINT,(__sighandler_t)sig_int_hndl);
	if(argc < 2){
		printf("useage: %s <IP>[ port]\r\nconnect to 3d printer netif on <ip>:<port default to 3333>",argv[0]); fflush(stdout);
		return 0;
	}
	ip_str = argv[1];
	if(argc > 2){
		port_str = argv[2];
	} else {
		port_str = "3333";
	}
	//process args
	server.sock_in.sin_family = AF_INET;
	port = strtol(port_str,NULL,10);
	server.sock_in.sin_port = htons( port );
	inet_pton(AF_INET,ip_str,&(server.sock_in.sin_addr.s_addr));
	printf("Connecting to %s:%d.\r\n",ip_str,port); fflush(stdout);

	
	port = 1;
	printer_fd = 1;

	printer_fd = socket(AF_INET,SOCK_STREAM,0);
	//printer_fd = open("test_pipe",O_RDWR);
	if(printer_fd < 0){
		status = PROG_ERR_NO_SOCKET;
		printf("Error no socket\r\n"); fflush(stdout);
		goto PROG_FAILED;
	} else {
		//printf("Socket fd opened: %d.\r\n",printer_fd); fflush(stdout);
	}
	
	//connect to server
	status = connect(printer_fd,&(server.sock_addr),sizeof(server));
	if(status < 0){
		status = PROG_ERR_FAILED_CONNECT;
		printf("Error failed connect\r\n"); fflush(stdout);
		goto PROG_FAILED;
	} else {

		printf("Connected to server.\r\n"); fflush(stdout);
		setsockopt(printer_fd,SOL_SOCKET,SO_REUSEADDR,&port,sizeof(int));

	}

	//set non block
	status = fcntl(printer_fd,F_GETFL,0);
	if(status < 0){
		status = PROG_ERR_FAILED_SET_NONBLK;
		printf("Error Failed to set_non_blk\r\n"); fflush(stdout);
		goto PROG_FAILED;
	} else {
		status |= O_NONBLOCK;
		//printf("Set non block.\r\n"); fflush(stdout);
	}

	fcntl(printer_fd,F_SETFL,status);

	//test if it is printer
	status = fd_wait_untill(printer_fd, PRINTER_ID_SUB_STR , PRINTER_CHECK_T_OUT_MS);
	

	if(status == 0){
		status = PROG_ERR_NOT_A_PRINTER;
		printf("Error Peer is not a compatable printer interface\r\n"); fflush(stdout);
		goto PROG_FAILED;
	} else {
		printf("Peer is a compatable printer interface.\r\n"); fflush(stdout);
	}
	
	//set up term for reading key stroke
	status = fcntl(0,F_GETFL,0) | O_NONBLOCK;
	fcntl(0,F_SETFL,status);
	tcgetattr(0,&old_term);
	tcgetattr(0,&char_term);
	char_term.c_lflag &= ~(ICANON | ECHO);
	tcsetattr(0,TCSANOW,&char_term);

	printf("\r\n==================================\r\n -\t<any Gcode Mcode command>\r\n -\tP <file name>: M32 <file name>\r\n -\t#|Q: exit program\r\n -\tL: M20\r\n -\tS: report print status\r\n -\tT: report print time\r\n -\tN: report nozzle temp\r\n -\t?: print help\r\n"); fflush(stdout);
	
				//main system loop
	while(pipe_stat){
		//read stdin
		int key = wait_key(0,5);
		if(key != -1){
			switch (key)
			{
			case '\n':
				/* commit */
				if(!cmd_cursor){
					//don't commit empty commands
					//only new line
					write(1,"\r\n>",3);
					break;
				}
				cmd_ptr_hist = (cmd_ptr + 1) & CMD_HIST_LEN_MASK;
				if(cmd_buffer[cmd_ptr][0] == 'P'){
					cmd_cursor = sprintf(incomming_buffer,"M32 %s",cmd_buffer[cmd_ptr]+1); fflush(stdout);
					strncpy(cmd_buffer[cmd_ptr],incomming_buffer,CMD_MAX_LEN-1);
					write(1,"\r>",2);
					write(1,cmd_buffer[cmd_ptr],cmd_cursor);
				} else if(cmd_buffer[cmd_ptr][0] == 'L'){
					cmd_cursor = 3;
					strncpy(cmd_buffer[cmd_ptr],"M20",CMD_MAX_LEN-1);
					write(1,"\r>",2);
					write(1,cmd_buffer[cmd_ptr],cmd_cursor);
				} else if(cmd_buffer[cmd_ptr][0] == 'S'){
					cmd_cursor = 3;
					strncpy(cmd_buffer[cmd_ptr],"M27",CMD_MAX_LEN-1);
					write(1,"\r>",2);
					write(1,cmd_buffer[cmd_ptr],cmd_cursor);
				} else if(cmd_buffer[cmd_ptr][0] == 'T'){
					cmd_cursor = 3;
					strncpy(cmd_buffer[cmd_ptr],"M31",CMD_MAX_LEN-1);
					write(1,"\r>",2);
					write(1,cmd_buffer[cmd_ptr],cmd_cursor);
				} else if(cmd_buffer[cmd_ptr][0] == 'N'){
					cmd_cursor = 4;
					strncpy(cmd_buffer[cmd_ptr],"M105",CMD_MAX_LEN-1);
					write(1,"\r>",2);
					write(1,cmd_buffer[cmd_ptr],cmd_cursor);
				} else if(cmd_buffer[cmd_ptr][0] == '#' || cmd_buffer[cmd_ptr][0] == 'Q'){
					write(1,"\r\n",2);
					status = 0;
					pipe_stat = 0;
					break;
				} else if(cmd_buffer[cmd_ptr][0] == '?'){
					printf("\r\n==================================\r\n -\t<any Gcode Mcode command>\r\n -\tP <file name>: M32 <file name>\r\n -\t#|Q: exit program\r\n -\tL: M20\r\n -\tS: report print status\r\n -\tT: report print time\r\n -\tN: report nozzle temp\r\n -\t?: print help\r\n"); fflush(stdout);
					cmd_ptr = (cmd_ptr + 1) & CMD_HIST_LEN_MASK;
					write(1,"\r>",2);
					cmd_cursor = 0;
					break;
				}

				cmd_buffer[cmd_ptr][cmd_cursor++] = key;
				write(printer_fd,cmd_buffer[cmd_ptr],cmd_cursor);
				//write(1,cmd_buffer[cmd_ptr],cmd_cursor);
				write(1,"\r\n>",3);
				
				cmd_cursor = 0;
				cmd_ptr = (cmd_ptr + 1) & CMD_HIST_LEN_MASK;
				break;
			
			case 27:
				// arrows
				wait_key(0,0);
				key = wait_key(0,0);
				switch (key)
				{
				case 'A':
					//up
				case 'B':
					//down
					{
						int cmd_ptr_mark = cmd_ptr_hist;
						//find last non empty buffer
						do{
							//decrement to last none 0 len entry
							//increment till bump into current cmd entry
							cmd_ptr_mark = (cmd_ptr_mark - (key == 'A') + (key == 'B') * (cmd_ptr_hist != cmd_ptr)) & CMD_HIST_LEN_MASK;


							cmd_cursor = strlen(cmd_buffer[cmd_ptr_mark]);
							cmd_cursor -= (cmd_cursor > 0) * (cmd_buffer[cmd_ptr_mark][cmd_cursor - 1] == '\n');
						}while(cmd_cursor == 0 && cmd_ptr_hist != cmd_ptr_mark);
						//update history pointer
						cmd_ptr_hist = cmd_ptr_mark;
						
						cmd_buffer[cmd_ptr][cmd_cursor] = 0;
						write(1,"\r                                                                \r>",67);
						if(cmd_ptr_hist != cmd_ptr){
							//copy history to current working cmd entry
							memcpy(cmd_buffer[cmd_ptr],cmd_buffer[cmd_ptr_mark],cmd_cursor);
							printf("\r%d>",cmd_ptr_mark); fflush(stdout);
							//only print history if history pointer not equal current entry
							write(1,cmd_buffer[cmd_ptr],cmd_cursor);
						} else {
							//clear 
							cmd_cursor = 0;
						}
						tcflush(1,TCIFLUSH);
						
					}
					break;
				
				case 'C':
					//right
					break;
				
				case 'D':
					//left
					break;
				
				default:
					break;
				}
				break;
			
			case 127:
				if(!cmd_cursor) break;
				write(1,"\b \b",3);
				cmd_buffer[cmd_ptr][--cmd_cursor] = 0;
				break;

			default:
				//to upper case
				key -= (key >= 'a') * (key <= 'z') * ('a' - 'A');
				cmd_buffer[cmd_ptr][cmd_cursor++] = key;
				cmd_buffer[cmd_ptr][cmd_cursor] = 0;
				write(1,&key,1);
				break;
			}
		}
		//read target
		key = wait_key(printer_fd,5);
		STILL_PRINTER_KEY:
		if(key != -1){
			if(key == '\n'){
				incomming_buffer[incomming_ptr] = 0;
				for(int i = cmd_cursor + 1;i;i--){
					write(1,"\r",1);
				}
				write(1,incomming_buffer,incomming_ptr);
				write(1,"\r\n>",3);
				write(1,cmd_buffer[cmd_ptr],cmd_cursor);
				incomming_ptr = 0;
			} else {
				incomming_buffer[incomming_ptr++] = key;
				incomming_buffer[incomming_ptr] = 0;
			}
			key = wait_key(printer_fd,0);
			if(key != -1){
				goto STILL_PRINTER_KEY;
			}
		}

		
	}
	
	PROG_FAILED:
	switch (status)
	{
	case PROG_ERR_CONNECTION_CLOSED :{
		
	}
	case PROG_ERR_NOT_A_PRINTER :{
	}
	case PROG_ERR_FAILED_SET_NONBLK :{
	}
	case PROG_ERR_FAILED_CONNECT :{
		close(printer_fd);
	}
	case PROG_ERR_NO_SOCKET :{
	
	} break;
	default:
		close(printer_fd);
		break;
	}

	GRACEFUL_EXIT:
	int tt = fcntl(0,F_GETFL,0) & ~O_NONBLOCK;
	fcntl(0,F_SETFL,tt);
	tt = tcsetattr(0,TCSANOW,&old_term);
	write(1,"Program exit.\r\n",15);
	tcflush(0, TCIFLUSH);
	
	return status;
}


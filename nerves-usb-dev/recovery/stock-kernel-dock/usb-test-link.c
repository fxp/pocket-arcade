#define _GNU_SOURCE
#include <endian.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/usb/functionfs.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
struct speed_desc {
    struct usb_interface_descriptor iface;
    struct usb_endpoint_descriptor_no_audio out, in;
} __attribute__((packed));
struct descriptors {
    uint32_t magic,length,fs_count,hs_count;
    struct speed_desc fs,hs;
} __attribute__((packed));
struct strings_desc { uint32_t magic,length,count,langs; uint16_t language; char name[17]; } __attribute__((packed));
struct packet { uint8_t op,version; uint16_t size; char bytes[4092]; } __attribute__((packed));
enum { OPEN=1, DATA, CLOSE, ACK };
static int in_ep, out_ep;
static struct speed_desc endpoints(unsigned maxpacket) {
    struct speed_desc s={0};
    s.iface=(struct usb_interface_descriptor){.bLength=USB_DT_INTERFACE_SIZE,.bDescriptorType=USB_DT_INTERFACE,.bNumEndpoints=2,.bInterfaceClass=USB_CLASS_VENDOR_SPEC,.iInterface=1};
    s.out=(struct usb_endpoint_descriptor_no_audio){.bLength=USB_DT_ENDPOINT_SIZE,.bDescriptorType=USB_DT_ENDPOINT,.bEndpointAddress=1,.bmAttributes=USB_ENDPOINT_XFER_BULK,.wMaxPacketSize=htole16(maxpacket)};
    s.in=s.out;s.in.bEndpointAddress=USB_DIR_IN|2;return s;
}
static ssize_t packet_io(int fd,struct packet *p,int output) {
    ssize_t n;do n=output?write(fd,p,sizeof(*p)):read(fd,p,sizeof(*p));while(n<0 && errno==EINTR);
    return n;
}
static int message(uint8_t op,const void *data,size_t size) {
    struct packet p={.op=op,.version=1,.size=htole16((uint16_t)size)};
    if(size)memcpy(p.bytes,data,size);
    return packet_io(in_ep,&p,1)==sizeof(p);
}
static void *from_ssh(void *arg) {
    int fd=*(int *)arg;char buf[4092];ssize_t n;
    while((n=read(fd,buf,sizeof(buf)))>0)if(!message(DATA,buf,(size_t)n))break;
    message(CLOSE,NULL,0);return NULL;
}
static int local_ssh(void) {
    int fd=socket(AF_INET,SOCK_STREAM|SOCK_CLOEXEC,0);
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(22385),.sin_addr={htonl(INADDR_LOOPBACK)}};
    if(fd>=0 && connect(fd,(struct sockaddr *)&addr,sizeof(addr))==0)return fd;
    if(fd>=0)close(fd);
    return -1;
}
static void session(void) {
    struct packet p;
    int fd=local_ssh();
    if(fd<0){message(CLOSE,NULL,0);return;}
    if(!message(ACK,NULL,0)){close(fd);return;}
    pthread_t thread;
    if(pthread_create(&thread,NULL,from_ssh,&fd)){close(fd);return;}
    while(packet_io(out_ep,&p,0)==sizeof(p)) {
        if(p.version!=1 || p.op!=DATA)break;
        size_t off=0,n=le16toh(p.size);if(n>sizeof(p.bytes))break;
        while(off<n) {ssize_t w=write(fd,p.bytes+off,n-off);if(w<1)goto done;off+=w;}
    }
done:
    shutdown(fd,SHUT_RDWR);pthread_join(thread,NULL);close(fd);
}
static void *control_events(void *arg) {
    int fd=*(int *)arg; struct usb_functionfs_event ev[4];
    while(read(fd,ev,sizeof(ev))>0){}
    return NULL;
}
int main(int argc,char **argv) {
    if(argc!=3 || chdir(argv[1]))return 1;
    signal(SIGPIPE,SIG_IGN);
    int ep0=open("ep0",O_RDWR|O_CLOEXEC);if(ep0<0)return 2;
    struct descriptors d={htole32(FUNCTIONFS_DESCRIPTORS_MAGIC),htole32(sizeof(d)),htole32(3),htole32(3),endpoints(64),endpoints(512)};
    struct strings_desc s={htole32(FUNCTIONFS_STRINGS_MAGIC),htole32(sizeof(s)),htole32(1),htole32(1),htole16(0x0409),"Stock Bench Link"};
    if(write(ep0,&d,sizeof(d))!=(ssize_t)sizeof(d)||write(ep0,&s,sizeof(s))!=(ssize_t)sizeof(s)){perror("descriptors");return 3;}
    out_ep=open("ep1",O_RDONLY|O_CLOEXEC);in_ep=open("ep2",O_WRONLY|O_CLOEXEC);if(out_ep<0||in_ep<0)return 4;
    pthread_t thread;if(pthread_create(&thread,NULL,control_events,&ep0))return 5;
    int ready=open(argv[2],O_WRONLY|O_CREAT|O_TRUNC,0600);if(ready>=0)close(ready);
    for(;;) {
        struct packet p;
        if(packet_io(out_ep,&p,0)==sizeof(p)) {if(p.op==OPEN && p.version==1)session();}
        else usleep(150000);
    }
}

/* The game's sockets in the browser, which has none (part of hle.c). The game's curl speaks plain HTTP over them: what it sends is
   collected until the request is whole, goes to the relay (web-port/relay/worker.js, a Cloudflare Worker) as it is, and the relay's answer, a whole
   HTTP response, is what the socket then receives. This runs on the game's network thread, which may wait for it. */
int web_relay(const char*host,int port,const void*req,u32 n,void**out,u32*on);
#define NWS 32
static CRITICAL_SECTION*mx(u32 a);
typedef struct{int used,port,done,cont,nb;char host[128];u8*tx;u32 ntx;u8*rx;u32 nrx,pos;}Ws;static Ws wss[NWS];static CRITICAL_SECTION*wcs(void){static u32 w;return mx((u32)&w);}
static Ws*ws_(u32 f){u32 i=(f&~SK)-1;return (int)f>0&&f&SK&&i<NWS&&wss[i].used?&wss[i]:0;}
/* names get made-up addresses, 10.77.0.1 and on, which connect() turns back */
static char wnames[64][128];static int nwn;
static u32 name_ip(const char*n){EnterCriticalSection(wcs());int i=0;while(i<nwn&&_stricmp(wnames[i],n))i++;if(i==nwn){if(nwn<64)nwn++;else i=63;snprintf(wnames[i],128,"%s",n);}LeaveCriticalSection(wcs());return 10|77<<8|(u32)(i+1)<<24;}
H(socket){EnterCriticalSection(wcs());for(int i=0;i<NWS;i++)if(!wss[i].used){memset(&wss[i],0,sizeof wss[i]);wss[i].used=1;LeaveCriticalSection(wcs());RET((i+1)|SK);return;}LeaveCriticalSection(wcs());gerr=24;RET(-1);}
H(close){u32 f=A(0);Ws*s=ws_(f);if(s){free(s->tx);free(s->rx);s->tx=s->rx=0;s->used=0;RET(0);return;}RET(f&SK?-1:close(f));}
H(connect){Ws*s=ws_(A(0));u32 a=A(1);if(!s||A(2)<8||M16(a)!=2){gerr=22;RET(-1);return;}u32 ip=M32(a+4);int i=(int)(ip>>24)-1;s->port=M8(a+2)<<8|M8(a+3);
 if((ip&0xffffff)==(10|77<<8)&&i>=0&&i<nwn)snprintf(s->host,128,"%s",wnames[i]);else snprintf(s->host,128,"%u.%u.%u.%u",ip&255,ip>>8&255,ip>>16&255,ip>>24);RET(0);}
static const char*ws_head(const char*h,const char*e,const char*k){size_t n=strlen(k);for(const char*p=h;p<e;){const char*q=memchr(p,'\n',e-p);if(!q)q=e;if((size_t)(q-p)>n&&!_strnicmp(p,k,n))return p+n;p=q+1;}return 0;}
static void ws_go(Ws*s){if(s->done||!s->ntx)return;s->tx[s->ntx]=0;const char*h=(char*)s->tx,*e=strstr(h,"\r\n\r\n");if(!e)return;e+=4;
 const char*l=ws_head(h,e,"Content-Length:"),*x=ws_head(h,e,"Expect:");u32 body=l?strtoul(l,0,10):0,have=s->ntx-(u32)(e-h);
 if(have<body){if(x&&!s->cont){s->cont=1;s->rx=(u8*)strdup("HTTP/1.1 100 Continue\r\n\r\n");s->nrx=25;s->pos=0;}return;}   /* curl waits a second for this before it sends the rest */
 char ln[90];int k=strcspn(h,"\r");snprintf(ln,sizeof ln,"%.*s",k>80?80:k,h);void*r=0;u32 n=0;int st=web_relay(s->host,s->port,s->tx,s->ntx,&r,&n);LOG("net %s %s: %s, %u bytes",s->host,ln,st?"ok":"failed",n);
 u32 left=s->rx?s->nrx-s->pos:0;u8*b=malloc(left+n+1);if(left)memcpy(b,s->rx+s->pos,left);if(n)memcpy(b+left,r,n);free(r);free(s->rx);s->rx=b;s->nrx=left+n;s->pos=0;s->ntx=0;s->done=1;}
static u32 ws_send(CPU*c,u32 f,const void*p,u32 n){Ws*s=ws_(f);if(!s||s->done){gerr=32;return -1;}if(n>32u<<20||s->ntx+n>32u<<20){gerr=105;return -1;}u8*t=realloc(s->tx,s->ntx+n+1);if(!t){gerr=12;return -1;}s->tx=t;memcpy(t+s->ntx,p,n);s->ntx+=n;ws_go(s);return n;}
static u32 ws_recv(CPU*c,u32 f,void*p,u32 n,int peek){Ws*s=ws_(f);if(!s){gerr=9;return -1;}u32 k=s->nrx-s->pos;if(k){if(k>n)k=n;memcpy(p,s->rx+s->pos,k);if(!peek)s->pos+=k;return k;}if(s->done)return 0;gerr=11;return -1;}
H(send){u32 r=ws_send(c,A(0),P(1),A(2));RET(r);}H(recv){u32 r=ws_recv(c,A(0),P(1),A(2),A(3)&2);RET(r);}
H(sendto){u32 r=ws_send(c,A(0),P(1),A(2));RET(r);}H(recvfrom){u32 r=ws_recv(c,A(0),P(1),A(2),A(3)&2);RET(r);}
H(read){u32 f=A(0),r=f&SK?ws_recv(c,f,P(1),A(2),0):(u32)read(f,P(1),A(2));RET(r);}H(write){u32 f=A(0),r=f&SK?ws_send(c,f,P(1),A(2)):(u32)write(f,P(1),A(2));RET(r);}
H(writev){u32 f=A(0),v=A(1),n=A(2),t=0;for(u32 i=0;i<n;i++){u32 r=f&SK?ws_send(c,f,(void*)M32(v+8*i),M32(v+8*i+4)):(u32)write(f,(void*)M32(v+8*i),M32(v+8*i+4));if((int)r<0){if(!t)t=r;break;}t+=r;}RET(t);}
H(bind){RET(0);}H(listen){gerr=95;RET(-1);}
static void ws_addr(u32 p,u32 pn,u32 ip,int port){if(!p||!pn)return;u8 b[16]={2,0,port>>8,port};memcpy(b+4,&ip,4);u32 n=M32(pn);memcpy((void*)p,b,n<16?n:16);M32(pn)=16;}
H(getpeername){Ws*s=ws_(A(0));if(!s||!s->host[0]){gerr=107;RET(-1);return;}ws_addr(A(1),A(2),name_ip(s->host),s->port);RET(0);}H(getsockname){if(!ws_(A(0))){gerr=9;RET(-1);return;}ws_addr(A(1),A(2),10|77<<8,40000);RET(0);}
H(getsockopt){if(A(3)&&A(4)&&M32(A(4))>=4){M32(A(3))=0;M32(A(4))=4;}RET(ws_(A(0))?0:-1);}H(setsockopt){RET(0);}
H(fcntl){Ws*s=ws_(A(0));if(s&&A(1)==4)s->nb=!!(A(2)&04000);RET(s&&A(1)==3?2|(s->nb?04000:0):0);}H(ioctl){RET(ws_(A(0))&&A(1)==0x5421?0:-1);}
H(poll){u32 p=A(0),n=A(1);int to=(int)A(2);u32 t0=GetTickCount();for(;;){u32 r=0;
 for(u32 i=0;i<n;i++){u32 f=M32(p+8*i);u16 e=M16(p+8*i+4),o=0;if((int)f>=0){Ws*s=ws_(f);if(!s)o=32;else{if(s->nrx>s->pos||s->done)o|=e&0x43;if(!s->done)o|=e&0x104;}}M16(p+8*i+6)=o;r+=!!o;}
 if(r||(to>=0&&GetTickCount()-t0>=(u32)to)){RET(r);return;}Sleep(5);}}
/* flags, family, type, protocol, address length, name, address, next */
H(getaddrinfo){const char*h=S(0);u32 g=A(2);if(!h||!*h){RET(8);return;}u32*b=calloc(1,64);b[1]=2;b[2]=g&&M32(g+8)?M32(g+8):1;b[3]=6;b[4]=16;b[6]=(u32)(b+8);int port=S(1)?atoi(S(1)):0;
 u8*a=(u8*)(b+8);a[0]=2;a[2]=port>>8;a[3]=port;u32 q[4],ip;ip=sscanf(h,"%u.%u.%u.%u",q,q+1,q+2,q+3)==4?q[0]|q[1]<<8|q[2]<<16|q[3]<<24:name_ip(h);memcpy(a+4,&ip,4);M32(A(3))=(u32)b;RET(0);}
H(freeaddrinfo){u32 p=A(0);while(p){u32 n=M32(p+28);free((void*)p);p=n;}}
H(gethostname){snprintf(S(0),A(1),"browser");RET(0);}
H(inet_ntop){if(A(0)!=2){RET(0);return;}u8*b=P(1);snprintf(S(2),A(3),"%u.%u.%u.%u",b[0],b[1],b[2],b[3]);RET(A(2));}
H(inet_pton){u32 q[4];char x;if(A(0)!=2||sscanf(S(1),"%u.%u.%u.%u%c",q,q+1,q+2,q+3,&x)!=4||q[0]>255||q[1]>255||q[2]>255||q[3]>255){RET(0);return;}M32(A(2))=q[0]|q[1]<<8|q[2]<<16|q[3]<<24;RET(1);}

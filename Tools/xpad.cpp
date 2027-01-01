// A pretended Xbox 360 pad on the ViGEm bus that is on this computer: xpad.exe <seconds> . Uses everything in turn and says how it is shaken. Build: cl /EHsc xpad.cpp
#include <windows.h>
#include <setupapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>
#pragma comment(lib,"setupapi.lib")
static const GUID Bus={0x96E42B22,0xF5E9,0x42F8,{0xB0,0x43,0xED,0x0F,0x93,0x2F,0x01,0x4F}};
#define W(i) CTL_CODE(0x2a,0x801+(i),METHOD_BUFFERED,FILE_WRITE_DATA)
#pragma pack(push,4)
struct Ver{ULONG Size,Version;}; struct Plug{ULONG Size,Serial;int Type;USHORT V,P;}; struct Un{ULONG Size,Serial;};
struct Rep{ULONG Size,Serial;USHORT B;BYTE L,R;SHORT LX,LY,RX,RY;};
#pragma pack(pop)
struct Note{ULONG Size,Serial;BYTE L,S,Led;};
static HANDLE H=INVALID_HANDLE_VALUE;static ULONG s=1;static volatile bool quit=false;
// what the game wants it to feel like
DWORD WINAPI feel(void*){int n=0;while(!quit&&n<60){Note N={sizeof(Note),s};DWORD g=0;OVERLAPPED o={};o.hEvent=CreateEventW(0,1,0,0);BOOL ok=DeviceIoControl(H,CTL_CODE(0x2a,0xA01,METHOD_BUFFERED,FILE_WRITE_DATA|FILE_READ_DATA),&N,sizeof(N),&N,sizeof(N),&g,&o);if(!ok&&GetLastError()==ERROR_IO_PENDING)ok=GetOverlappedResult(H,&o,&g,1);CloseHandle(o.hEvent);if(!ok)break;if(N.L||N.S){++n;printf("shakes: %u %u\n",N.L,N.S);fflush(stdout);}}return 0;}
int main(int c,char**v){
 double sec=c>1?atof(v[1]):10; int still=c>2;
 HDEVINFO D=SetupDiGetClassDevsW(&Bus,0,0,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE); 
 auto io=[&](DWORD code,void*p,DWORD n){DWORD g=0;OVERLAPPED o={};o.hEvent=CreateEventW(0,1,0,0);BOOL ok=DeviceIoControl(H,code,p,n,p,n,&g,&o);if(!ok&&GetLastError()==ERROR_IO_PENDING)ok=GetOverlappedResult(H,&o,&g,1);DWORD e=ok?0:GetLastError();CloseHandle(o.hEvent);return e;};
 for(DWORD i=0;;++i){SP_DEVICE_INTERFACE_DATA I={sizeof(I)};if(!SetupDiEnumDeviceInterfaces(D,0,&Bus,i,&I))break;DWORD n=0;SetupDiGetDeviceInterfaceDetailW(D,&I,0,0,&n,0);std::vector<BYTE>b(n);auto*q=(SP_DEVICE_INTERFACE_DETAIL_DATA_W*)b.data();q->cbSize=sizeof(*q);if(!SetupDiGetDeviceInterfaceDetailW(D,&I,q,n,0,0))continue;
  H=CreateFileW(q->DevicePath,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,FILE_FLAG_OVERLAPPED|FILE_FLAG_NO_BUFFERING|FILE_FLAG_WRITE_THROUGH,0);if(H==INVALID_HANDLE_VALUE){printf("bus %lu: error %lu\n",i,GetLastError());continue;}Ver V={sizeof(V),1};DWORD e=io(W(2),&V,sizeof(V));printf("bus %lu: version check %lu\n",i,e);if(!e)break;CloseHandle(H);H=INVALID_HANDLE_VALUE;}
 if(H==INVALID_HANDLE_VALUE){printf("no bus\n");return 1;}
 DWORD e=1;for(;s<20;++s){Plug P={sizeof(P),s,0,0x045E,0x028E};e=io(W(0),&P,sizeof(P));if(!e)break;}
 printf("plug in %lu: %lu\n",s,e);if(e)return 1;Un U={sizeof(U),s};printf("ready: %lu\n",io(W(3),&U,sizeof(U)));fflush(stdout);CreateThread(0,0,feel,0,0,0);
 ULONGLONG t0=GetTickCount64();DWORD last=99;while((GetTickCount64()-t0)<sec*1000){int k=(int)((GetTickCount64()-t0)/600)%6;Rep R={sizeof(R),s};if(!still){if(k==0){R.B=0x1000;R.R=255;R.LX=26000;}if(k==1){R.L=R.R=255;R.LX=-9000;}if(k==2)R.B=0x4000;if(k==3)R.B=0x0002;if(k==4)R.R=230;}DWORD x=io(W(0x201),&R,sizeof(R));if(x!=last){printf("report: %lu\n",x);last=x;}Sleep(8);}
 quit=true;printf("out: %lu\n",io(W(1),&U,sizeof(U)));CloseHandle(H);return 0;}

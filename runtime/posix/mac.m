/* macOS window, input, OpenGL, text, sound and file dialogs. Nothing newer than 10.8 is used without asking first.
   The main thread belongs to Cocoa; the game runs on a thread of its own and gets the same messages Windows would send. */
#define HOST_HEAP
#include "win.h"
#undef INFINITE
#undef GetCurrentProcess
#import <Cocoa/Cocoa.h>
#import <CoreText/CoreText.h>
#import <AudioToolbox/AudioToolbox.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl.h>
#import <dlfcn.h>
void logf_(const char*,...);extern char exe_dir[1024],save_dir[1024];
int plat_w=1280,plat_h=720;static NSWindow*win;static NSOpenGLContext*ctx;static volatile int resized,mini;static id activity;
#define POST(m,w,l) PostMessageW(0,m,(WPARAM)(w),(LPARAM)(l))
/* ---- keys */
static const char codes[]="asdfhgzxcv\0bqweryt123465=97-80]ou[ip\0lj'k;\\,/nm.";   /* US positions, for layouts without Latin letters */
static int vkey(NSEvent*e){int k=[e keyCode];switch(k){case 49:return VK_SPACE;case 48:return VK_TAB;case 53:return VK_ESCAPE;case 51:return VK_BACK;case 117:return VK_DELETE;case 36:case 76:return VK_RETURN;case 123:return VK_LEFT;case 124:return VK_RIGHT;case 125:return VK_DOWN;case 126:return VK_UP;case 99:return VK_F3;case 96:return VK_F5;case 103:return VK_F11;case 111:return VK_F12;}
 NSString*s=[e charactersIgnoringModifiers];unichar c=[s length]?[s characterAtIndex:0]:0;if((!c||c>126)&&k<(int)sizeof codes-1)c=codes[k];
 if(k>=18&&k<=29&&k!=24&&k!=27)c=codes[k];   /* the number row, also with Shift and on layouts that need Shift for digits */
 if(c>='a'&&c<='z')return c-32;if((c>='A'&&c<='Z')||(c>='0'&&c<='9'))return c;if(c==';'||c==':')return VK_OEM_1;return 0;}
static NSUInteger mods;
static void flags(NSUInteger f){static const struct{NSUInteger m;int v;}t[]={{NSShiftKeyMask,VK_SHIFT},{NSControlKeyMask|NSCommandKeyMask,VK_CONTROL},{NSAlternateKeyMask,VK_MENU}};
 for(int i=0;i<3;i++){int a=(mods&t[i].m)!=0,b=(f&t[i].m)!=0;if(a!=b)POST(b?WM_KEYDOWN:WM_KEYUP,t[i].v,0);}mods=f;}
static int held_vk[128];
static void key_down(NSEvent*e){int v=vkey(e),k=[e keyCode]&127;NSUInteger f=[e modifierFlags];int rep=[e isARepeat];flags(f);int alt=(f&NSAlternateKeyMask)&&!(f&(NSControlKeyMask|NSCommandKeyMask));
 if(v){held_vk[k]=v;POST(alt?WM_SYSKEYDOWN:WM_KEYDOWN,v,rep?1<<30:0);}if(f&(NSControlKeyMask|NSCommandKeyMask))return;
 NSString*s=[e characters];for(NSUInteger i=0;i<[s length];i++){unichar c=[s characterAtIndex:i];if(c==127)c=8;if(c==3)c=13;if(c==8||c==13||(c>=32&&c<127))POST(WM_CHAR,c,0);}}
static void key_up(NSEvent*e){int k=[e keyCode]&127;if(held_vk[k])POST(WM_KEYUP,held_vk[k],0);held_vk[k]=0;}
@interface View:NSView<NSWindowDelegate,NSApplicationDelegate>
@end
@implementation View
-(BOOL)acceptsFirstResponder{return YES;}-(BOOL)isOpaque{return YES;}-(BOOL)acceptsFirstMouse:(NSEvent*)e{return YES;}
-(BOOL)mouseDownCanMoveWindow{return NO;}
-(void)drawRect:(NSRect)r{}
-(LPARAM)at:(NSEvent*)e{NSPoint p=[self convertPoint:[e locationInWindow] fromView:nil];p=[self convertPointToBacking:p];int x=(int)p.x,y=plat_h-1-(int)p.y;if(x>32000)x=32000;if(x<-32000)x=-32000;if(y>32000)y=32000;if(y<-32000)y=-32000;return MAKELPARAM(x,y);}
-(void)mouseDown:(NSEvent*)e{POST(WM_LBUTTONDOWN,0,[self at:e]);}-(void)mouseUp:(NSEvent*)e{POST(WM_LBUTTONUP,0,[self at:e]);}-(void)mouseDragged:(NSEvent*)e{POST(WM_MOUSEMOVE,0,[self at:e]);}
-(void)scrollWheel:(NSEvent*)e{static double rest;double d=[e scrollingDeltaY];if([e hasPreciseScrollingDeltas])d=d*0.9;else{if(d>0&&d<1)d=1;if(d<0&&d>-1)d=-1;if(d>3)d=3;if(d<-3)d=-3;d*=120;}
 d+=rest;int n=(int)d;rest=d-n;if(!n)return;if(n>3000)n=3000;if(n<-3000)n=-3000;POST(WM_MOUSEWHEEL,(uint32_t)((uint32_t)(n&0xffff)<<16|([e modifierFlags]&(NSControlKeyMask|NSCommandKeyMask)?MK_CONTROL:0)),[self at:e]);}
-(void)keyDown:(NSEvent*)e{key_down(e);}-(void)keyUp:(NSEvent*)e{key_up(e);}-(void)flagsChanged:(NSEvent*)e{flags([e modifierFlags]);}
/* Cmd works like Ctrl. macOS never reports the release of a key pressed with Cmd, so it is let go at once */
-(BOOL)performKeyEquivalent:(NSEvent*)e{if([e type]!=NSKeyDown||!([e modifierFlags]&NSCommandKeyMask))return NO;int v=vkey(e);if(!v||strchr("QHMWF",v))return NO;key_down(e);key_up(e);return YES;}
-(void)size{NSRect r=[self convertRectToBacking:[self bounds]];int w=(int)r.size.width,h=(int)r.size.height;if(w<1)w=1;if(h<1)h=1;plat_w=w;plat_h=h;resized=1;POST(WM_SIZE,0,MAKELPARAM(w,h));}
-(void)windowDidResize:(NSNotification*)n{[self size];}-(void)windowDidChangeBackingProperties:(NSNotification*)n{[self size];}-(void)windowDidMove:(NSNotification*)n{resized=1;}
-(void)windowDidBecomeKey:(NSNotification*)n{POST(WM_ACTIVATE,1,0);}-(void)windowDidResignKey:(NSNotification*)n{memset(held_vk,0,sizeof held_vk);mods=0;POST(WM_ACTIVATE,0,0);}
-(void)windowDidMiniaturize:(NSNotification*)n{mini=1;}-(void)windowDidDeminiaturize:(NSNotification*)n{mini=0;}
-(BOOL)windowShouldClose:(id)s{POST(WM_CLOSE,0,0);return NO;}
-(NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)a{POST(WM_CLOSE,0,0);return NSTerminateLater;}   /* the game saves, then ends the process */
@end
/* ---- for the game's thread */
static void on_main(void(^b)(void)){if([NSThread isMainThread])b();else dispatch_sync(dispatch_get_main_queue(),b);}
void plat_gl(int vs){[ctx makeCurrentContext];GLint v=vs!=0;[ctx setValues:&v forParameter:NSOpenGLCPSwapInterval];}
void plat_swap(void){NSAutoreleasePool*p=[NSAutoreleasePool new];[ctx flushBuffer];if(resized){resized=0;GLint v[4];glGetIntegerv(GL_VIEWPORT,v);[ctx performSelectorOnMainThread:@selector(update) withObject:nil waitUntilDone:YES];glViewport(v[0],v[1],v[2],v[3]);}[p drain];}   /* the update may shrink the drawing area to the window */
void*plat_proc(const char*n){static void*h;static const char*ext;if(!h){h=dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL",RTLD_LAZY);const char*(*g)(unsigned)=dlsym(h,"glGetString");ext=g(0x1F03);if(!ext)ext="";}
 char b[80];if(strstr(n,"Framebuffer")||strstr(n,"Renderbuffer")||!strcmp(n,"glGenerateMipmap"))if(!strstr(ext,"GL_ARB_framebuffer_object")){snprintf(b,sizeof b,"%sEXT",n);void*f=dlsym(h,b);if(f)return f;}return dlsym(h,n);}
int plat_screen_h(void){__block int h=0;on_main(^{NSScreen*s=[win screen]?[win screen]:[NSScreen mainScreen];h=(int)([s frame].size.height*[s backingScaleFactor]);});return h>1440?1440:h;}
int plat_minimized(void){return mini;}
const char*plat_bundle(void){static char b[1024];if(!b[0])snprintf(b,sizeof b,"%s",[[[NSBundle mainBundle]bundlePath]fileSystemRepresentation]);return b;}
void plat_fullscreen(void){dispatch_async(dispatch_get_main_queue(),^{[win toggleFullScreen:nil];});}
void plat_url(const char*u){NSString*s=[[NSString alloc]initWithUTF8String:u];dispatch_async(dispatch_get_main_queue(),^{NSURL*l=s?[NSURL URLWithString:s]:nil;BOOL ok=l&&[[NSWorkspace sharedWorkspace]openURL:l];logf_("  browser: %s",ok?"ok":"failed");[s release];});}
int plat_fetch(const char*u,char*out,int n){int ok=0;out[0]=0;NSAutoreleasePool*p=[NSAutoreleasePool new];NSURL*l=[NSURL URLWithString:[NSString stringWithUTF8String:u]];
 NSURLRequest*q=l?[NSURLRequest requestWithURL:l cachePolicy:NSURLRequestReloadIgnoringLocalCacheData timeoutInterval:15]:nil;NSURLResponse*r=nil;NSError*e=nil;
 NSData*d=q?[NSURLConnection sendSynchronousRequest:q returningResponse:&r error:&e]:nil;int code=[r isKindOfClass:[NSHTTPURLResponse class]]?(int)[(NSHTTPURLResponse*)r statusCode]:0;
 if(d&&code==200){int k=(int)MIN((NSUInteger)(n-1),[d length]);memcpy(out,[d bytes],k);out[k]=0;ok=1;}
 else logf_("  fetch: status %d %s",code,e?[[e localizedDescription]UTF8String]:"");[p drain];return ok;}
void plat_box(const char*t,const char*s){NSString*a=[[NSString alloc]initWithUTF8String:t],*b=[[NSString alloc]initWithUTF8String:s];on_main(^{[NSApplication sharedApplication];NSAlert*w=[[NSAlert alloc]init];[w setMessageText:a?a:@""];[w setInformativeText:b?b:@""];[w runModal];[w release];});[a release];[b release];}
int plat_pick(int save,const char*title,const char*ext,const char*name,char*out,int n){__block int ok=0;
 on_main(^{NSAutoreleasePool*p=[NSAutoreleasePool new];NSSavePanel*w=save?[NSSavePanel savePanel]:[NSOpenPanel openPanel];[w setTitle:[NSString stringWithUTF8String:title]];[w setMessage:[NSString stringWithUTF8String:title]];
  NSString*e=[NSString stringWithUTF8String:ext];[w setAllowedFileTypes:strcmp(ext,"afsave")?[NSArray arrayWithObject:e]:[NSArray arrayWithObjects:e,@"zip",nil]];if(save){[w setNameFieldStringValue:[NSString stringWithUTF8String:name]];[w setCanCreateDirectories:YES];}
  if([w runModal]==NSFileHandlingPanelOKButton){const char*f=[[[w URL]path]fileSystemRepresentation];if(f&&strlen(f)<(size_t)n){strcpy(out,f);ok=1;}}[win makeKeyAndOrderFront:nil];[p drain];});return ok;}
void plat_pictures(char*p,int n){NSAutoreleasePool*o=[NSAutoreleasePool new];NSArray*a=NSSearchPathForDirectoriesInDomains(NSPicturesDirectory,NSUserDomainMask,YES);const char*s=[a count]?[[a objectAtIndex:0]fileSystemRepresentation]:0;if(s&&strlen(s)<(size_t)n)strcpy(p,s);else*p=0;[o drain];}
void plat_ini(char*p,int n){snprintf(p,n,"%s/config.ini",save_dir);if(!access(p,F_OK))return;char q[1100];snprintf(q,sizeof q,"%s/config.ini",exe_dir);FILE*f=fopen(q,"rb"),*g=f?fopen(p,"wb"):0;char b[4096];size_t k;while(g&&(k=fread(b,1,sizeof b,f))>0)fwrite(b,1,k,g);if(f)fclose(f);if(g)fclose(g);}
unsigned char*plat_text(const char*s,const char*font,int size,int bold,int al,int va,int*pw,int*ph){unsigned char*o=0;NSAutoreleasePool*pool=[NSAutoreleasePool new];
 NSString*str=[NSString stringWithUTF8String:s],*fn=[NSString stringWithUTF8String:font];if(!str)str=@"";if(!fn)fn=@"Arial";if(size<1)size=1;
 CTFontRef f=CTFontCreateWithName((CFStringRef)fn,size,NULL);if(bold){CTFontRef b=CTFontCreateCopyWithSymbolicTraits(f,0,NULL,kCTFontBoldTrait,kCTFontBoldTrait);if(b){CFRelease(f);f=b;}}
 CTTextAlignment a=al==2?kCTCenterTextAlignment:al==1?kCTRightTextAlignment:kCTLeftTextAlignment;CTLineBreakMode lb=kCTLineBreakByWordWrapping;CTParagraphStyleSetting st[2]={{kCTParagraphStyleSpecifierAlignment,sizeof a,&a},{kCTParagraphStyleSpecifierLineBreakMode,sizeof lb,&lb}};CTParagraphStyleRef ps=CTParagraphStyleCreate(st,2);
 NSDictionary*d=[NSDictionary dictionaryWithObjectsAndKeys:(id)f,(id)kCTFontAttributeName,(id)ps,(id)kCTParagraphStyleAttributeName,(id)kCFBooleanTrue,(id)kCTForegroundColorFromContextAttributeName,nil];NSAttributedString*as=[[[NSAttributedString alloc]initWithString:str attributes:d]autorelease];
 CTFramesetterRef fs=CTFramesetterCreateWithAttributedString((CFAttributedStringRef)as);CGSize z=CTFramesetterSuggestFrameSizeWithConstraints(fs,CFRangeMake(0,0),NULL,CGSizeMake(*pw?*pw:8192,100000),NULL);
 int th=(int)ceil(z.height)+1,w=*pw?*pw:(int)ceil(z.width)+2,h=*ph?*ph:th;if(w<1)w=1;if(h<1)h=1;if(w>8192)w=8192;if(h>8192)h=8192;o=lo_calloc(w,h);
 CGColorSpaceRef cs=CGColorSpaceCreateDeviceGray();CGContextRef c=o?CGBitmapContextCreate(o,w,h,8,w,cs,(CGBitmapInfo)kCGImageAlphaNone):NULL;
 if(c){CGContextSetShouldSmoothFonts(c,false);CGContextSetGrayFillColor(c,1,1);int y=va==2?(h-th)/2:va==1?h-th:0;if(y<0)y=0;CGMutablePathRef p=CGPathCreateMutable();CGPathAddRect(p,NULL,CGRectMake(0,h-y-th,w,th));CTFrameRef fr=CTFramesetterCreateFrame(fs,CFRangeMake(0,0),p,NULL);CTFrameDraw(fr,c);CFRelease(fr);CFRelease(p);CGContextRelease(c);}
 CGColorSpaceRelease(cs);CFRelease(fs);CFRelease(ps);CFRelease(f);[pool drain];*pw=w;*ph=h;return o;}
/* ---- MP3: the system's converter, fed a few frames at a time. Ending a batch with an error code keeps it ready for the next */
typedef struct{AudioConverterRef c;int ch,spf;const unsigned char*d;const uint32_t*fr;int n,i;uint32_t end;AudioStreamPacketDescription pd;}Mp;
#define MORE 'more'
void*plat_mp3_open(int rate,int ch,int spf){AudioStreamBasicDescription in={0},out={0};in.mSampleRate=out.mSampleRate=rate;in.mFormatID=kAudioFormatMPEGLayer3;in.mFramesPerPacket=spf;in.mChannelsPerFrame=out.mChannelsPerFrame=ch;
 out.mFormatID=kAudioFormatLinearPCM;out.mFormatFlags=kAudioFormatFlagIsSignedInteger|kAudioFormatFlagIsPacked;out.mBitsPerChannel=16;out.mFramesPerPacket=1;out.mBytesPerFrame=out.mBytesPerPacket=2*ch;
 AudioConverterRef c=0;OSStatus e=AudioConverterNew(&in,&out,&c);if(e){logf_("AudioConverterNew: %d",(int)e);return 0;}UInt32 pm=kConverterPrimeMethod_None;AudioConverterSetProperty(c,kAudioConverterPrimeMethod,sizeof pm,&pm);Mp*m=calloc(1,sizeof*m);m->c=c;m->ch=ch;m->spf=spf;return m;}
void plat_mp3_close(void*x){Mp*m=x;if(m){AudioConverterDispose(m->c);free(m);}}
static OSStatus feed(AudioConverterRef c,UInt32*n,AudioBufferList*b,AudioStreamPacketDescription**pd,void*x){Mp*m=x;if(m->i>=m->n){*n=0;return MORE;}uint32_t a=m->fr[m->i],e=m->i+1<m->n?m->fr[m->i+1]:m->end;m->i++;*n=1;b->mNumberBuffers=1;b->mBuffers[0].mData=(void*)(m->d+a);b->mBuffers[0].mDataByteSize=e-a;b->mBuffers[0].mNumberChannels=m->ch;m->pd=(AudioStreamPacketDescription){0,0,e-a};if(pd)*pd=&m->pd;return 0;}
int plat_mp3(void*x,const unsigned char*d,const uint32_t*fr,int n,uint32_t end,short*o){Mp*m=x;m->d=d;m->fr=fr;m->n=n;m->i=0;m->end=end;UInt32 k=n*m->spf+m->spf;AudioBufferList b;b.mNumberBuffers=1;b.mBuffers[0].mNumberChannels=m->ch;b.mBuffers[0].mDataByteSize=k*2*m->ch;b.mBuffers[0].mData=o;
 OSStatus e=AudioConverterFillComplexBuffer(m->c,feed,m,&k,&b,NULL);if(e&&e!=(OSStatus)MORE){static int said;if(said++<5)logf_("mp3: error %d",(int)e);AudioConverterReset(m->c);}return k;}
static void(*mixer)(short*);static int mframes;
static void fill(void*x,AudioQueueRef q,AudioQueueBufferRef b){mixer(b->mAudioData);b->mAudioDataByteSize=mframes*4;AudioQueueEnqueueBuffer(q,b,0,NULL);}
int plat_audio(void(*mix)(short*),int n,int rate){mixer=mix;mframes=n;AudioStreamBasicDescription f={0};f.mSampleRate=rate;f.mFormatID=kAudioFormatLinearPCM;f.mFormatFlags=kAudioFormatFlagIsSignedInteger|kAudioFormatFlagIsPacked;f.mBitsPerChannel=16;f.mChannelsPerFrame=2;f.mFramesPerPacket=1;f.mBytesPerFrame=f.mBytesPerPacket=4;
 AudioQueueRef q;OSStatus e=AudioQueueNewOutput(&f,fill,NULL,NULL,NULL,0,&q);if(e){logf_("AudioQueueNewOutput: %d",(int)e);return 0;}for(int i=0;i<4;i++){AudioQueueBufferRef b;if(AudioQueueAllocateBuffer(q,n*4,&b))break;memset(b->mAudioData,0,n*4);b->mAudioDataByteSize=n*4;AudioQueueEnqueueBuffer(q,b,0,NULL);}
 e=AudioQueueStart(q,NULL);if(e){logf_("AudioQueueStart: %d",(int)e);AudioQueueDispose(q,true);return 0;}return 1;}
/* ---- for test scripts: events that take the same way through Cocoa as real ones */
void plat_test(const char*t){char*s=strdup(t);dispatch_async(dispatch_get_main_queue(),^{int k=0,d=0,w=0,h=0;unsigned m=0;char c[8]="";NSInteger n=[win windowNumber];NSTimeInterval now=[[NSProcessInfo processInfo]systemUptime];
 if(sscanf(s,"key %d %7s %d %x",&k,c,&d,&m)>=3){NSString*ch=strcmp(c,"-")?[NSString stringWithUTF8String:c]:@" ";[NSApp postEvent:[NSEvent keyEventWithType:d?NSKeyDown:NSKeyUp location:NSZeroPoint modifierFlags:m timestamp:now windowNumber:n context:nil characters:ch charactersIgnoringModifiers:ch isARepeat:NO keyCode:k] atStart:NO];}
 if(sscanf(s,"click %d %d",&w,&h)==2)for(int i=0;i<2;i++)[NSApp postEvent:[NSEvent mouseEventWithType:i?NSLeftMouseUp:NSLeftMouseDown location:NSMakePoint(w,h) modifierFlags:0 timestamp:now windowNumber:n context:nil eventNumber:0 clickCount:1 pressure:1] atStart:NO];
 if(sscanf(s,"size %d %d",&w,&h)==2)[win setContentSize:NSMakeSize(w,h)];
 if(!strcmp(s,"min"))[win miniaturize:nil];if(!strcmp(s,"restore"))[win deminiaturize:nil];
 if(!strcmp(s,"front"))[win makeKeyAndOrderFront:nil];logf_("  [%s] key window %d, picture %dx%d, full screen %d",s,[win isKeyWindow],plat_w,plat_h,([win styleMask]&NSFullScreenWindowMask)!=0);free(s);});}
/* ---- start */
static NSMenuItem*item(NSMenu*m,NSString*t,SEL a,NSString*k){NSMenuItem*i=[m addItemWithTitle:t action:a keyEquivalent:k];return i;}
static void menus(void){NSMenu*bar=[[NSMenu new]autorelease],*a=[[NSMenu new]autorelease],*w=[[[NSMenu alloc]initWithTitle:@"Window"]autorelease];NSMenuItem*x=[bar addItemWithTitle:@"" action:NULL keyEquivalent:@""],*y=[bar addItemWithTitle:@"Window" action:NULL keyEquivalent:@""];
 item(a,@"Hide AlterFive GDPS",@selector(hide:),@"h");[a addItem:[NSMenuItem separatorItem]];item(a,@"Quit AlterFive GDPS",@selector(terminate:),@"q");[x setSubmenu:a];
 item(w,@"Minimize",@selector(performMiniaturize:),@"m");[item(w,@"Enter Full Screen",@selector(toggleFullScreen:),@"f") setKeyEquivalentModifierMask:NSControlKeyMask|NSCommandKeyMask];[y setSubmenu:w];[NSApp setMainMenu:bar];}
int main(int argc,char**argv){lo_init();NSAutoreleasePool*pool=[NSAutoreleasePool new];[NSApplication sharedApplication];[NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
 [[NSUserDefaults standardUserDefaults]registerDefaults:[NSDictionary dictionaryWithObjectsAndKeys:[NSNumber numberWithBool:NO],@"ApplePressAndHoldEnabled",[NSNumber numberWithBool:NO],@"NSQuitAlwaysKeepsWindows",nil]];menus();
 const char*res=[[[NSBundle mainBundle]resourcePath]fileSystemRepresentation];char sd[1024],ini[1100];const char*ev=getenv("AF_SAVE");
 if(ev)snprintf(sd,sizeof sd,"%s",ev);else{NSString*s=[NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory,NSUserDomainMask,YES)objectAtIndex:0];[[NSFileManager defaultManager]createDirectoryAtPath:s withIntermediateDirectories:YES attributes:nil error:NULL];snprintf(sd,sizeof sd,"%s/AlterFiveGDPS",[s fileSystemRepresentation]);}
 mkdir(sd,0755);snprintf(exe_dir,1024,"%s",res);snprintf(save_dir,1024,"%s",sd);plat_ini(ini,sizeof ini);wchar_t wi[1100];MultiByteToWideChar(CP_UTF8,0,ini,-1,wi,1100);int w=GetPrivateProfileIntW(L"video",L"window_width",1280,wi),h=GetPrivateProfileIntW(L"video",L"window_height",720,wi);if(w<320)w=320;if(h<180)h=180;
 NSRect r=NSMakeRect(0,0,w,h);win=[[NSWindow alloc]initWithContentRect:r styleMask:NSTitledWindowMask|NSClosableWindowMask|NSMiniaturizableWindowMask|NSResizableWindowMask backing:NSBackingStoreBuffered defer:NO];[win setTitle:@"AlterFive GDPS"];[win setReleasedWhenClosed:NO];[win setCollectionBehavior:NSWindowCollectionBehaviorFullScreenPrimary];[win setContentMinSize:NSMakeSize(320,180)];
 View*v=[[View alloc]initWithFrame:r];[v setWantsBestResolutionOpenGLSurface:YES];[win setContentView:v];[win setDelegate:v];[NSApp setDelegate:v];[win makeFirstResponder:v];[win center];
 NSOpenGLPixelFormatAttribute at[]={NSOpenGLPFADoubleBuffer,NSOpenGLPFAAccelerated,NSOpenGLPFAColorSize,24,NSOpenGLPFADepthSize,24,NSOpenGLPFAStencilSize,8,0},at2[]={NSOpenGLPFADoubleBuffer,NSOpenGLPFAColorSize,24,0};
 NSOpenGLPixelFormat*pf=[[NSOpenGLPixelFormat alloc]initWithAttributes:at];if(!pf)pf=[[NSOpenGLPixelFormat alloc]initWithAttributes:at2];ctx=pf?[[NSOpenGLContext alloc]initWithFormat:pf shareContext:nil]:nil;if(!ctx){plat_box("AlterFive GDPS","This Mac could not start OpenGL.");return 3;}
 [win makeKeyAndOrderFront:nil];[ctx setView:v];[ctx update];[v size];[NSApp activateIgnoringOtherApps:YES];
 NSProcessInfo*pi=[NSProcessInfo processInfo];if([pi respondsToSelector:@selector(beginActivityWithOptions:reason:)])activity=[[pi beginActivityWithOptions:(NSActivityOptions)(0x00FFFFFFULL|0xFF00000000ULL) reason:@"game"]retain];   /* 10.9: no App Nap */
 game_start(res,sd);[NSApp run];[pool drain];return 0;}

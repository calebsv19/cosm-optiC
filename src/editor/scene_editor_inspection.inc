#include "render/render_helper.h"
/* One bounded child, immutable document snapshot, no shared render job state. */
static struct {
    char dir[PATH_MAX],scene[PATH_MAX],message[192];
    SDL_Rect buttons[7];
    int panels;
    SDL_Renderer *renderer;
    int index,shown;
    pid_t pid;
    unsigned long long revision;
    bool loaded,ready;
#if USE_VULKAN
    VkRendererTexture texture;
#else
    SDL_Texture *texture;
#endif
} studio;

static void inspection_clear(void){
    if(studio.loaded){
#if USE_VULKAN
        vk_renderer_queue_texture_destroy(studio.renderer,&studio.texture);
#else
        SDL_DestroyTexture(studio.texture);
#endif
        memset(&studio.texture,0,sizeof studio.texture);
    }
    studio.loaded=studio.ready=false;
}
static bool inspection_poll(void){
    if(!studio.pid)return false;
    int code=0;
    pid_t done=waitpid(studio.pid,&code,WNOHANG);
    if(done==0 || (done<0 && errno==EINTR))return false;
    studio.pid=0;
    studio.ready=done>0 && WIFEXITED(code) && !WEXITSTATUS(code);
    snprintf(studio.message,sizeof studio.message,"%s %.132s",studio.ready?"V3 raw / 8 spp":"Failed, see inspection.log in",studio.dir);
    return true;
}
static bool inspection_event(const SDL_Event *e,int index){
    if(studio.shown!=index || e->type!=SDL_MOUSEBUTTONDOWN || e->button.button!=SDL_BUTTON_LEFT)return false;
    int i=0;
    while(i<7 && !inside(studio.buttons[i],e->button.x,e->button.y))i++;
    if(i==7)return false;
    if(i==6 && !RayTracingDeepRenderDesktopHost_HasActiveWork()){assignment_open(6);return true;}
    if(i==6 || studio.pid)return true;
    inspection_clear();
    studio.revision=SceneEditorDocumentRevision();studio.index=index;
    snprintf(studio.scene,sizeof studio.scene,"%s",SceneEditorDocumentPath());
    char *script=getenv("OPTIC_INSPECTION_SCRIPT"),*cli=getenv("OPTIC_INSPECTION_RENDERER");
    char *python=getenv("OPTIC_INSPECTION_PYTHON"),*modes[]={"fit","rake","detail","stroke","compare","series"};
    if(!python)python="python3";
    if(!script || !cli || access(script,R_OK) || access(cli,X_OK)){
        strcpy(studio.message,"Configure OPTIC_INSPECTION_SCRIPT and OPTIC_INSPECTION_RENDERER");return true;
    }
    char file[PATH_MAX];
    const char *tmp=getenv("TMPDIR");
    strcpy(studio.message,"Unable to prepare V3 inspection");
    if(snprintf(studio.dir,sizeof studio.dir,"%s/optic-study-XXXXXX",tmp?tmp:"/tmp")>=(int)sizeof studio.dir ||
       !mkdtemp(studio.dir) || snprintf(file,sizeof file,"%s/snapshot.json",studio.dir)>=(int)sizeof file ||
       !SceneEditorDocumentInspectionSnapshot(index,file))return true;
    char *args[]={python,script,studio.dir,studio.scene,cli,modes[i],NULL};
    pid_t pid;
    if(!posix_spawnp(&pid,python,NULL,NULL,args,environ)){
        studio.panels=i==4?2:i==5?3:1;studio.pid=pid;strcpy(studio.message,"Rendering V3 inspection...");
    }
    return true;
}
static int inspection_draw(SDL_Renderer *r,SDL_Rect b,int y,int index){
    const char *modes[]={"V3 fit","Raking light","Detail","Stroke","Saved / edit","Far to near"};
    memset(studio.buttons,0,sizeof studio.buttons);
    studio.shown=index;
    if(y+56>b.y+b.h)return y;
    for(int i=0;i<6;i++){
        studio.buttons[i]=(SDL_Rect){b.x+(i%3)*(b.w/3),y+(i/3)*28,b.w/3-3,24};
        draw(r,studio.buttons[i],modes[i],false);
    }
    y+=56;
    if(y+28<=b.y+b.h){
        studio.buttons[6]=(SDL_Rect){b.x,y,b.w,24};
        draw(r,studio.buttons[6],"Record contact from round foot...",false);y+=28;
    }
    if(!*studio.message)return y;
    if(studio.index!=index || studio.revision!=SceneEditorDocumentRevision() ||
       strcmp(studio.scene,SceneEditorDocumentPath())){
        inspection_clear();
        if(!studio.pid)return y;
    }
    if(studio.ready && !studio.loaded){
        char file[PATH_MAX];
        snprintf(file,sizeof file,"%s/oidn.bmp",studio.dir);
        if(!access(file,R_OK))
            snprintf(studio.message,sizeof studio.message,"V3 + OIDN / 8 spp, raw in %.126s",studio.dir);
        else snprintf(file,sizeof file,"%s/preview/frames/frame_0000.bmp",studio.dir);
        SDL_Surface *im=SDL_LoadBMP(file);
        if(im){
            studio.renderer=r;
#if USE_VULKAN
            studio.loaded=vk_renderer_upload_sdl_surface_with_filter(r,im,&studio.texture,VK_FILTER_LINEAR)==VK_SUCCESS;
#else
            studio.texture=SDL_CreateTextureFromSurface(r,im);
            studio.loaded=studio.texture!=NULL;
#endif
            SDL_FreeSurface(im);
        }
        if(!studio.loaded){studio.ready=false;strcpy(studio.message,"V3 preview upload failed");}
    }
    if(studio.loaded && studio.renderer==r){
        int w=b.w<480?b.w:480;
        SDL_Rect rect={b.x,y,w,w*9/(16*studio.panels)};
        if(y+rect.h<=b.y+b.h){
#if USE_VULKAN
            vk_renderer_draw_texture(r,&studio.texture,NULL,&rect);
#else
            SDL_RenderCopy(r,studio.texture,NULL,&rect);
#endif
            y+=rect.h;
        }
    }
    if(y<b.y+b.h)y+=SceneEditorLabelWrapped(r,(SDL_Rect){b.x,y,b.w,b.y+b.h-y},studio.message,(SDL_Color){195,210,220,255});
    return y;
}

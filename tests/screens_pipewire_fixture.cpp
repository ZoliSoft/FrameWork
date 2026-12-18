// LD_PRELOAD fixture: two mapped frames, no PipeWire server or desktop connection.
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <unistd.h>

struct TestStream {
  const pw_stream_events *events{}; void *data{};
  spa_hook_list hooks{};
  uint32_t node{}; bool available=false;
  std::vector<uint8_t> pixels;
  spa_chunk chunk{}; spa_data plane{}; spa_buffer buffer{}; pw_buffer pwBuffer{};
};
struct TestLoop{std::vector<TestStream *> streams;};
struct TestCore{spa_interface interface{};spa_hook_list hooks{};int fd=-1;TestLoop *loop=nullptr;};
static void record(const char *action,uint32_t node) {
  auto *f=fopen(getenv("FRAMEWORK_TEST_PW_LOG"),"a");
  if(f){fprintf(f,"%s %u\n",action,node);fclose(f);}
}
static int listenCore(void *object,spa_hook *hook,const pw_core_events *events,void *data) {
  spa_hook_list_append(&static_cast<TestCore *>(object)->hooks,hook,events,data); return 0;
}
static pw_core_methods methods=[] {pw_core_methods m{};m.version=PW_VERSION_CORE_METHODS;m.add_listener=listenCore;return m;}();
static void frame(TestStream &s) {
  s.available=true; s.events->process(s.data);
}
extern "C" {
void pw_init(int *,char ***) {}
pw_thread_loop *pw_thread_loop_new(const char *,const spa_dict *) {return reinterpret_cast<pw_thread_loop *>(new TestLoop);}
pw_loop *pw_thread_loop_get_loop(pw_thread_loop *loop) {return reinterpret_cast<pw_loop *>(loop);}
void pw_thread_loop_destroy(pw_thread_loop *loop) {delete reinterpret_cast<TestLoop *>(loop);}
void pw_thread_loop_stop(pw_thread_loop *) {}
void pw_thread_loop_lock(pw_thread_loop *) {}
void pw_thread_loop_unlock(pw_thread_loop *) {}
pw_context *pw_context_new(pw_loop *loop,pw_properties *,size_t) {return reinterpret_cast<pw_context *>(loop);}
void pw_context_destroy(pw_context *) {}
pw_core *pw_context_connect_fd(pw_context *context,int fd,pw_properties *,size_t) {
  auto *core=new TestCore;core->fd=fd;core->loop=reinterpret_cast<TestLoop *>(context);spa_hook_list_init(&core->hooks);
  core->interface=SPA_INTERFACE_INIT(PW_TYPE_INTERFACE_Core,PW_VERSION_CORE,&methods,core);
  return reinterpret_cast<pw_core *>(core);
}
int pw_core_disconnect(pw_core *object) {auto *core=reinterpret_cast<TestCore *>(object);close(core->fd);delete core;return 0;}
pw_stream *pw_stream_new(pw_core *object,const char *,pw_properties *props) {
  auto *core=reinterpret_cast<TestCore *>(object);
  pw_properties_free(props); auto *s=new TestStream; spa_hook_list_init(&s->hooks); core->loop->streams.push_back(s);
  return reinterpret_cast<pw_stream *>(s);
}
void pw_stream_add_listener(pw_stream *stream,spa_hook *hook,const pw_stream_events *events,void *data) {
  auto &s=*reinterpret_cast<TestStream *>(stream);s.events=events;s.data=data;
  spa_hook_list_append(&s.hooks,hook,events,data);
}
int pw_stream_connect(pw_stream *stream,pw_direction,uint32_t node,pw_stream_flags,const spa_pod **,uint32_t) {
  auto &s=*reinterpret_cast<TestStream *>(stream);s.node=node;record("connect",node);return 0;
}
int pw_stream_update_params(pw_stream *stream,const spa_pod **params,uint32_t count) {
  for(uint32_t i=0;i<count;++i)if(SPA_POD_OBJECT_ID(params[i])==SPA_PARAM_EnumFormat){
    const auto *prop=spa_pod_find_prop(params[i],nullptr,SPA_FORMAT_VIDEO_maxFramerate);spa_fraction rate{};
    // The helper asks for a range (minimum to the rate it wants) since PipeWire's maxFramerate range
    // fix; a plain fraction is read the same way. A choice's first value is the rate asked for.
    uint32_t values=0,choice=0;const spa_pod *value=prop?spa_pod_get_values(&prop->value,&values,&choice):nullptr;
    if(value && values && spa_pod_get_fraction(value,&rate)==0 && rate.denom){char text[48];std::snprintf(text,sizeof(text),"fps-%u",rate.num/rate.denom);record(text,reinterpret_cast<TestStream *>(stream)->node);}
  }
  return 0;
}
int pw_thread_loop_start(pw_thread_loop *loop) {
  for(auto *s:reinterpret_cast<TestLoop *>(loop)->streams) {
    spa_video_info_raw info{};info.format=SPA_VIDEO_FORMAT_BGRA;
    info.size=std::getenv("FRAMEWORK_TEST_ULTRAWIDE")?spa_rectangle{3440,1440}:spa_rectangle{s->node==10?2u:4u,2};
    s->pixels.resize(size_t(info.size.width)*info.size.height*4);
    uint8_t pod[512];spa_pod_builder builder=SPA_POD_BUILDER_INIT(pod,sizeof(pod));
    auto *format=spa_format_video_raw_build(&builder,SPA_PARAM_Format,&info);
    s->events->param_changed(s->data,SPA_PARAM_Format,format);
    s->chunk.size=info.size.width*info.size.height*4;s->chunk.stride=info.size.width*4;
    for(unsigned i=0;i<s->chunk.size;i+=4) {
      s->pixels[i]=s->node;s->pixels[i+1]=2;s->pixels[i+2]=3;s->pixels[i+3]=255;
    }
    s->plane.type=SPA_DATA_MemPtr;s->plane.data=s->pixels.data();s->plane.maxsize=s->pixels.size();s->plane.chunk=&s->chunk;
    s->buffer.n_datas=1;s->buffer.datas=&s->plane;s->pwBuffer.buffer=&s->buffer;
    s->events->state_changed(s->data,PW_STREAM_STATE_PAUSED,PW_STREAM_STATE_STREAMING,nullptr);
    frame(*s);
  }
  return 0;
}
pw_buffer *pw_stream_dequeue_buffer(pw_stream *stream) {
  auto &s=*reinterpret_cast<TestStream *>(stream);
  if(!s.available)return nullptr;s.available=false;return &s.pwBuffer;
}
int pw_stream_queue_buffer(pw_stream *,pw_buffer *) {return 0;}
int pw_stream_set_active(pw_stream *stream,bool active) {
  auto &s=*reinterpret_cast<TestStream *>(stream);record(active?"resume":"pause",s.node);
  if(active)frame(s);return 0;
}
void pw_stream_destroy(pw_stream *stream) {
  auto *s=reinterpret_cast<TestStream *>(stream);record("destroy",s->node);delete s;
}
}

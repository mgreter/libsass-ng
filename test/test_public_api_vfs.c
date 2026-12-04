#include "content_helpers.h"
#include "test.h"
#include <sass.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

typedef struct { const char* data; size_t length; int loads, releases; enum SassVfsStatus status; } Source;
static struct SassVfs* vfs_with_limits(size_t bytes, size_t files) {
  struct SassVfs* v = sass_vfs_create();
  if (!v) return NULL;
  if (sass_vfs_set_byte_limit(v, bytes) != SASS_VFS_OK || sass_vfs_set_file_limit(v, files) != SASS_VFS_OK) {
    sass_vfs_delete(v); return NULL;
  }
  return v;
}
static struct SassVfs* vfs_with_options(size_t bytes, size_t files, const char* base,
  enum SassVfsDuplicatePolicy policy, SassVfsWarning warning, void* cookie, bool disk) {
  struct SassVfs* v = vfs_with_limits(bytes, files);
  if (!v) return NULL;
  if ((base && sass_vfs_set_base(v, base) != SASS_VFS_OK) ||
      (warning && sass_vfs_set_warning(v, warning, cookie) != SASS_VFS_OK) ||
      sass_vfs_set_duplicate_policy(v, policy) != SASS_VFS_OK ||
      sass_vfs_set_disk_fallback(v, disk) != SASS_VFS_OK) { sass_vfs_delete(v); return NULL; }
  return v;
}
static enum SassVfsStatus ADDCALL load(void* cookie, struct SassVfsBuffer* buffer) {
  Source* s = (Source*)cookie;
  buffer->bytes = NULL; buffer->length = 0; buffer->release = NULL; buffer->release_cookie = NULL;
  ++s->loads; if (s->status != SASS_VFS_OK) return s->status;
  buffer->bytes = (char*)sass_alloc_memory(s->length ? s->length : 1);
  if (!buffer->bytes) return SASS_VFS_OUT_OF_MEMORY;
  memcpy(buffer->bytes, s->data, s->length); buffer->length = s->length; return SASS_VFS_OK;
}
static void cache_and_pins(void) {
  Source a = {"a\0b",3,0,0,SASS_VFS_OK}, b = {"bb",2,0,0,SASS_VFS_OK}, c = {"cc",2,0,0,SASS_VFS_OK};
  struct SassVfs* v = vfs_with_limits(5,2); struct SassVfsView *x = NULL, *y = NULL; bool exists = false;
  assert(v); assert(sass_vfs_register(v,"/v/a",&a,load)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/v/b",&b,load)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/v/c",&c,load)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/v/a",&a,load)==SASS_VFS_EXISTS);
  assert(sass_vfs_exists(v,"/v/other/../a",&exists)==SASS_VFS_OK && exists && a.loads==0);
  assert(sass_vfs_acquire(v,"/v/a",&x)==SASS_VFS_OK);
  assert(sass_vfs_get_view_length(x)==3 && memcmp(sass_vfs_get_view_data(x),"a\0b",3)==0);
  assert(sass_vfs_discard(v,"/v/a")==SASS_VFS_PINNED);
  assert(sass_vfs_acquire(v,"/v/b",&y)==SASS_VFS_OK); sass_vfs_release(y);
  assert(sass_vfs_acquire(v,"/v/c",&y)==SASS_VFS_OK); sass_vfs_release(y);
  assert(sass_vfs_get_view_data(x)[2]=='b'); sass_vfs_release(x);
  assert(sass_vfs_acquire(v,"/v/b",&y)==SASS_VFS_OK && b.loads==2); sass_vfs_release(y);
  assert(sass_vfs_get_loaded_bytes(v)==4 && sass_vfs_get_loaded_files(v)==2);
  assert(sass_vfs_discard(v,"/v/b")==SASS_VFS_OK);
  assert(sass_vfs_get_loaded_files(v)==1); sass_vfs_delete(v);
}
static void limits_and_failure(void) {
  Source a = {"long",4,0,0,SASS_VFS_OK}, b = {"x",1,0,0,SASS_VFS_LOAD_FAILED};
  struct SassVfs* v = vfs_with_limits(3,1); struct SassVfsView* x = NULL;
  assert(sass_vfs_register(v,"/a",&a,load)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/b",&b,load)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/a",&x)==SASS_VFS_LIMIT && x==NULL);
  assert(sass_vfs_acquire(v,"/b",&x)==SASS_VFS_LOAD_FAILED && x==NULL);
  assert(sass_vfs_acquire(v,"/missing",&x)==SASS_VFS_NOT_FOUND);
  sass_vfs_delete(v);
}
static void compile_virtual(void) {
  Source a={"@use 'module'; @import 'legacy'; a {v: module.$v}",49,0,0,SASS_VFS_OK};
  Source b={"$v: 42;",7,0,0,SASS_VFS_OK}; Source c={"b {x: 1}",8,0,0,SASS_VFS_OK};
  struct SassVfs* v = vfs_with_limits(64,1); struct SassCompiler* compiler = sass_make_compiler();
  struct SassImport* input; const char* output;
  a.length=strlen(a.data); b.length=strlen(b.data); c.length=strlen(c.data);
  assert(v && compiler); assert(sass_vfs_register(v,"/virtual/input.scss",&a,load)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/virtual/_module.scss",&b,load)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/virtual/_legacy.scss",&c,load)==SASS_VFS_OK);
  assert(sass_compiler_set_vfs(compiler,v)==SASS_VFS_OK);
  sass_compiler_set_suppress_stderr(compiler,true); sass_compiler_set_work_directory(compiler,"/virtual");
  input=sass_make_file_import("input.scss"); sass_compiler_set_entry_point(compiler,input); sass_delete_import(input);
  sass_compiler_parse(compiler); sass_compiler_compile(compiler); sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler)==0); output=sass_compiler_get_output_string(compiler);
  assert(output && strstr(output,"42") && strstr(output,"x: 1"));
  assert(a.loads==1 && b.loads==1 && c.loads==1);
  sass_delete_compiler(compiler); sass_vfs_delete(v);
}
static void pinned_limit_and_lru(void) {
  Source a={"a",1,0,0,SASS_VFS_OK}, b={"b",1,0,0,SASS_VFS_OK}, c={"c",1,0,0,SASS_VFS_OK};
  struct SassVfs* v=vfs_with_limits(2,2); struct SassVfsView *x=NULL,*y=NULL;
  assert(v && sass_vfs_register(v,"/a",&a,load)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/b",&b,load)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/c",&c,load)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/a",&x)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/b",&y)==SASS_VFS_OK);
  { struct SassVfsView* z=NULL; assert(sass_vfs_acquire(v,"/c",&z)==SASS_VFS_LIMIT && !z); }
  sass_vfs_release(x); sass_vfs_release(y);
  assert(sass_vfs_acquire(v,"/a",&x)==SASS_VFS_OK); sass_vfs_release(x);
  assert(sass_vfs_acquire(v,"/c",&x)==SASS_VFS_OK); sass_vfs_release(x);
  assert(sass_vfs_acquire(v,"/a",&x)==SASS_VFS_OK && a.loads==1); sass_vfs_release(x);
  assert(sass_vfs_acquire(v,"/b",&x)==SASS_VFS_OK && b.loads==2); sass_vfs_release(x);
  assert(c.loads==2); sass_vfs_delete(v);
}
static void direct_content_and_disk_isolation(void) {
  Source part={"$value: 7;",10,0,0,SASS_VFS_OK};
  struct SassVfs* v=vfs_with_limits(0,0); struct SassCompiler* c=sass_make_compiler();
  struct SassImport* in; char path[4096]; char *slash, *back;
  assert(v && c); assert(sass_vfs_register(v,"/virtual/_part.scss",&part,load)==SASS_VFS_OK);
  assert(sass_compiler_set_vfs(c,v)==SASS_VFS_OK);
  in=test_content_import("@use 'part'; a {v: part.$value}","/virtual/input.scss");
  assert(in); sass_compiler_set_suppress_stderr(c,true); sass_compiler_set_entry_point(c,in); sass_delete_import(in);
  sass_compiler_parse(c); sass_compiler_compile(c); sass_compiler_render(c);
  assert(sass_compiler_get_status(c)==0 && strstr(sass_compiler_get_output_string(c),"7"));
  sass_delete_compiler(c);
  assert(strlen(__FILE__) + 40 < sizeof(path)); strcpy(path,__FILE__);
  slash=strrchr(path,'/'); back=strrchr(path,'\\'); if (!slash || (back && back>slash)) slash=back;
  assert(slash); strcpy(slash+1,"spec-runner-fixtures/loose/input.scss");
  c=sass_make_compiler(); in=sass_make_file_import(path); assert(c && in);
  sass_compiler_set_suppress_stderr(c,true); sass_compiler_set_entry_point(c,in); sass_delete_import(in);
  sass_compiler_parse(c); sass_compiler_compile(c); sass_compiler_render(c);
  assert(sass_compiler_get_status(c)==0); sass_delete_compiler(c);
  c=sass_make_compiler(); in=sass_make_file_import(path); assert(c && in);
  assert(sass_compiler_set_vfs(c,v)==SASS_VFS_OK);
  sass_compiler_set_suppress_stderr(c,true); sass_compiler_set_entry_point(c,in); sass_delete_import(in);
  sass_compiler_parse(c); assert(sass_compiler_get_status(c)!=0);
  assert(strstr(sass_error_get_formatted(sass_compiler_get_error(c)),"VFS path not registered"));
  sass_delete_compiler(c); sass_vfs_delete(v);
}
static void compiler_reports_cache_failure(void) {
  Source a={"a { b: c }",10,0,0,SASS_VFS_OK};
  struct SassVfs* v=vfs_with_limits(3,0); struct SassCompiler* c=sass_make_compiler();
  struct SassImport* in=sass_make_file_import("/virtual/input.scss");
  assert(v && c && in); assert(sass_vfs_register(v,"/virtual/input.scss",&a,load)==SASS_VFS_OK);
  assert(sass_compiler_set_vfs(c,v)==SASS_VFS_OK); sass_compiler_set_suppress_stderr(c,true);
  sass_compiler_set_entry_point(c,in); sass_delete_import(in); sass_compiler_parse(c);
  assert(sass_compiler_get_status(c)!=0);
  assert(strstr(sass_error_get_formatted(sass_compiler_get_error(c)),"VFS cache limit exceeded"));
  assert(a.loads==1); sass_delete_compiler(c); sass_vfs_delete(v);
}
static void ADDCALL duplicate_warning(void* cookie, const char* path) {
  int* warnings = (int*)cookie;
  assert(strstr(path, "/base/file.scss")); ++*warnings;
}
static void registration_base_and_collisions(void) {
  Source a={"a { value: 1 }",14,0,0,SASS_VFS_OK}, b={"a { value: 2 }",14,0,0,SASS_VFS_OK};
  int warnings=0; bool exists=false; struct SassVfsView* view=NULL;
  struct SassVfs* v=vfs_with_options(0,0,"/base",SASS_VFS_DUPLICATE_WARN,duplicate_warning,&warnings,false);
  struct SassCompiler* c; struct SassImport* in;
  assert(v && strstr(sass_vfs_get_base(v), "/base"));
  assert(sass_vfs_register(v,"file.scss",&a,load)==SASS_VFS_OK);
  assert(sass_vfs_exists(v,"./file.scss",&exists)==SASS_VFS_OK && exists);
  assert(sass_vfs_acquire(v,"file.scss",&view)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"file.scss",&b,load)==SASS_VFS_PINNED && warnings==0);
  sass_vfs_release(view);
  assert(sass_vfs_register(v,"file.scss",&b,load)==SASS_VFS_OK && warnings==1);
  assert(sass_vfs_acquire(v,"file.scss",&view)==SASS_VFS_OK && sass_vfs_get_view_data(view)[11]=='2');
  sass_vfs_release(view);
  c=sass_make_compiler(); in=sass_make_file_import("file.scss");
  assert(c && in && sass_compiler_set_vfs(c,v)==SASS_VFS_OK);
  sass_compiler_set_entry_point(c,in); sass_delete_import(in); sass_compiler_set_suppress_stderr(c,true);
  sass_compiler_parse(c); sass_compiler_compile(c); sass_compiler_render(c);
  if (sass_compiler_get_status(c)) fprintf(stderr, "%s\n", sass_error_get_formatted(sass_compiler_get_error(c)));
  assert(sass_compiler_get_status(c)==0 && strstr(sass_compiler_get_output_string(c),"2"));
  sass_delete_compiler(c); sass_vfs_delete(v);
  assert(!vfs_with_options(0,0,NULL,SASS_VFS_DUPLICATE_WARN,NULL,NULL,false));
}
static void disk_fallback(void) {
  char base[4096]; char *slash, *back;
  struct SassVfs *v, *limited; struct SassVfsView* view=NULL;
  struct SassCompiler* c; struct SassImport* in; bool exists=false;
  Source bad={"",0,0,0,SASS_VFS_LOAD_FAILED};
  assert(strlen(__FILE__) + 30 < sizeof(base)); strcpy(base,__FILE__);
  slash=strrchr(base,'/'); back=strrchr(base,'\\'); if (!slash || (back && back>slash)) slash=back;
  assert(slash); strcpy(slash+1,"spec-runner-fixtures/loose");
  v=vfs_with_options(0,0,base,SASS_VFS_DUPLICATE_STRICT,NULL,NULL,true);
  assert(v && sass_vfs_exists(v,"input.scss",&exists)==SASS_VFS_OK && exists);
  assert(sass_vfs_acquire(v,"input.scss",&view)==SASS_VFS_OK);
  assert(sass_vfs_get_loaded_files(v)==1 && sass_vfs_get_loaded_bytes(v)==sass_vfs_get_view_length(view));
  assert(sass_vfs_register(v,"input.scss",&bad,load)==SASS_VFS_PINNED);
  sass_vfs_release(view);
  assert(sass_vfs_register(v,"input.scss",&bad,load)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"input.scss",&view)==SASS_VFS_LOAD_FAILED && !view && bad.loads==1);
  sass_vfs_delete(v);
  v=vfs_with_options(0,0,base,SASS_VFS_DUPLICATE_STRICT,NULL,NULL,true);
  c=sass_make_compiler(); in=sass_make_file_import("input.scss");
  assert(v && c && in && sass_compiler_set_vfs(c,v)==SASS_VFS_OK);
  sass_compiler_set_entry_point(c,in); sass_delete_import(in); sass_compiler_set_suppress_stderr(c,true);
  sass_compiler_parse(c); sass_compiler_compile(c); sass_compiler_render(c);
  assert(sass_compiler_get_status(c)==0 && sass_vfs_get_loaded_files(v)>=2);
  sass_delete_compiler(c); sass_vfs_delete(v);
  limited=vfs_with_options(1,0,base,SASS_VFS_DUPLICATE_STRICT,NULL,NULL,true);
  assert(limited && sass_vfs_acquire(limited,"input.scss",&view)==SASS_VFS_LIMIT && !view);
  assert(sass_vfs_get_loaded_bytes(limited)==0); sass_vfs_delete(limited);
}
typedef struct { const char* text; int loads, destroys; enum SassVfsStatus status; } ArchiveSource;
static enum SassVfsStatus ADDCALL reload_archive(void* cookie, struct SassHrx** out) {
  ArchiveSource* source=(ArchiveSource*)cookie;
  ++source->loads; *out=NULL;
  if (source->status!=SASS_VFS_OK) return source->status;
  return sass_hrx_parse_copy(source->text,strlen(source->text),out,NULL)==SASS_HRX_OK ? SASS_VFS_OK : SASS_VFS_LOAD_FAILED;
}
static void ADDCALL destroy_archive_cookie(void* cookie) { ++((ArchiveSource*)cookie)->destroys; }
static struct SassHrx* make_archive(const char* text) {
  struct SassHrx* archive=NULL;
  assert(sass_hrx_parse_copy(text,strlen(text),&archive,NULL)==SASS_HRX_OK && archive);
  return archive;
}
static void archive_backing(void) {
  ArchiveSource source={"<=> a\na\n<=> b\nbb",0,0,SASS_VFS_OK};
  Source other={"x",1,0,0,SASS_VFS_OK};
  struct SassVfs* v=vfs_with_limits(3,1); struct SassVfsView *a=NULL,*b=NULL,*c=NULL;
  struct SassHrx* archive=make_archive(source.text);
  assert(v && sass_vfs_mount_hrx(v,"/mount",NULL,archive,&source,reload_archive,destroy_archive_cookie)==SASS_VFS_OK);
  assert(sass_vfs_get_loaded_files(v)==1 && sass_vfs_get_loaded_bytes(v)==3 && source.loads==0);
  assert(sass_vfs_register(v,"/other",&other,load)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/mount/a",&a)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/mount/b",&b)==SASS_VFS_OK);
  assert(sass_vfs_get_view_length(a)==1 && sass_vfs_get_view_data(a)[0]=='a');
  assert(sass_vfs_get_view_length(b)==2 && memcmp(sass_vfs_get_view_data(b),"bb",2)==0);
  assert(sass_vfs_discard(v,"/mount/b")==SASS_VFS_PINNED);
  assert(sass_vfs_acquire(v,"/other",&c)==SASS_VFS_LIMIT && !c);
  sass_vfs_release(a); assert(sass_vfs_discard(v,"/mount/a")==SASS_VFS_PINNED); sass_vfs_release(b);
  assert(sass_vfs_acquire(v,"/other",&c)==SASS_VFS_OK); sass_vfs_release(c);
  assert(sass_vfs_get_loaded_bytes(v)==1 && sass_vfs_get_loaded_files(v)==1);
  source.status=SASS_VFS_LOAD_FAILED;
  assert(sass_vfs_acquire(v,"/mount/a",&a)==SASS_VFS_LOAD_FAILED && !a);
  source.status=SASS_VFS_OK; source.text="<=> changed\nx";
  assert(sass_vfs_acquire(v,"/mount/a",&a)==SASS_VFS_LOAD_FAILED && !a);
  source.text="<=> a\na\n<=> b\nbb";
  assert(sass_vfs_acquire(v,"/mount/a",&a)==SASS_VFS_OK && source.loads==3);
  assert(sass_vfs_acquire(v,"/mount/b",&b)==SASS_VFS_OK && source.loads==3);
  assert(sass_vfs_get_loaded_files(v)==1 && sass_vfs_get_loaded_bytes(v)==3);
  sass_vfs_release(a); sass_vfs_release(b); sass_vfs_delete(v); assert(source.destroys==1);
}
static void archive_collisions(void) {
  ArchiveSource source={"<=> a\nx\n<=> b\ny",0,0,SASS_VFS_OK};
  Source other={"z",1,0,0,SASS_VFS_OK}; bool exists=true;
  struct SassVfs* v=vfs_with_limits(0,0); struct SassHrx* archive=make_archive(source.text);
  assert(sass_vfs_register(v,"/m/b",&other,load)==SASS_VFS_OK);
  assert(sass_vfs_mount_hrx(v,"/m",NULL,archive,&source,reload_archive,destroy_archive_cookie)==SASS_VFS_EXISTS);
  assert(source.destroys==0 && sass_hrx_get_count(archive)==2);
  assert(sass_vfs_exists(v,"/m/a",&exists)==SASS_VFS_OK && !exists);
  sass_hrx_delete(archive); sass_vfs_delete(v);
  v=vfs_with_options(0,0,NULL,SASS_VFS_DUPLICATE_ALLOW,NULL,NULL,false);
  archive=make_archive(source.text);
  assert(sass_vfs_mount_hrx(v,"/m",NULL,archive,&source,reload_archive,destroy_archive_cookie)==SASS_VFS_OK);
  { struct SassVfsView* view=NULL;
    assert(sass_vfs_acquire(v,"/m/a",&view)==SASS_VFS_OK);
    assert(sass_vfs_register(v,"/m/b",&other,load)==SASS_VFS_PINNED);
    sass_vfs_release(view);
  }
  assert(sass_vfs_register(v,"/m/b",&other,load)==SASS_VFS_OK);
  assert(sass_vfs_get_loaded_files(v)==1 && sass_vfs_get_loaded_bytes(v)==2);
  assert(sass_vfs_register(v,"/m/a",&other,load)==SASS_VFS_OK && source.destroys==1);
  assert(sass_vfs_get_loaded_files(v)==0); sass_vfs_delete(v);
}
static void ADDCALL archive_warning(void* cookie, const char* path) {
  assert(strstr(path,"/m/")); ++*(int*)cookie;
}
static void archive_limits_and_replacement(void) {
  ArchiveSource first={"<=> a\nx\n<=> b\ny",0,0,SASS_VFS_OK};
  ArchiveSource second={"<=> a\nnew\n<=> c\nz",0,0,SASS_VFS_OK};
  struct SassHrx *archive, *candidate; struct SassVfsView* view=NULL; bool exists=false;
  struct SassVfs* v=vfs_with_limits(1,1);
  archive=make_archive(first.text);
  assert(sass_vfs_mount_hrx(v,"/m",NULL,archive,&first,reload_archive,destroy_archive_cookie)==SASS_VFS_OK);
  assert(sass_vfs_get_loaded_files(v)==0 && sass_vfs_get_loaded_bytes(v)==0);
  assert(sass_vfs_acquire(v,"/m/a",&view)==SASS_VFS_LIMIT && !view && first.loads==1);
  sass_vfs_delete(v); assert(first.destroys==1);
  { int warnings=0;
    v=vfs_with_options(0,0,NULL,SASS_VFS_DUPLICATE_WARN,archive_warning,&warnings,false);
    archive=make_archive(first.text); candidate=make_archive(second.text);
    assert(sass_vfs_mount_hrx(v,"/m",NULL,archive,&first,reload_archive,destroy_archive_cookie)==SASS_VFS_OK);
    assert(sass_vfs_acquire(v,"/m/b",&view)==SASS_VFS_OK);
    assert(sass_vfs_mount_hrx(v,"/m",NULL,candidate,&second,reload_archive,destroy_archive_cookie)==SASS_VFS_PINNED);
    assert(second.destroys==0 && sass_hrx_get_count(candidate)==2 && warnings==0);
    assert(sass_vfs_exists(v,"/m/c",&exists)==SASS_VFS_OK && !exists);
    sass_vfs_release(view);
    assert(sass_vfs_mount_hrx(v,"/m",NULL,candidate,&second,reload_archive,destroy_archive_cookie)==SASS_VFS_OK && warnings==1);
    assert(sass_vfs_get_loaded_files(v)==2 && sass_vfs_get_loaded_bytes(v)==6);
    assert(sass_vfs_acquire(v,"/m/a",&view)==SASS_VFS_OK);
    assert(sass_vfs_get_view_length(view)==3 && memcmp(sass_vfs_get_view_data(view),"new",3)==0);
    sass_vfs_release(view); sass_vfs_delete(v);
    assert(first.destroys==2 && second.destroys==1);
  }
}
static void filesystem_roots(void) {
  ArchiveSource archive_source={"<=> member\nx",0,0,SASS_VFS_OK};
  Source file={"y",1,0,0,SASS_VFS_OK}; bool exists=false;
  struct SassVfsView* view=NULL; struct SassHrx* archive=make_archive(archive_source.text);
  struct SassVfs* v=vfs_with_options(0,0,"/",SASS_VFS_DUPLICATE_STRICT,NULL,NULL,false);
  assert(v && sass_vfs_register(v,"relative",&file,load)==SASS_VFS_OK);
  assert(sass_vfs_exists(v,"/relative",&exists)==SASS_VFS_OK && exists);
  assert(sass_vfs_mount_hrx(v,"/",NULL,archive,&archive_source,reload_archive,destroy_archive_cookie)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/member",&view)==SASS_VFS_OK && sass_vfs_get_view_data(view)[0]=='x');
  sass_vfs_release(view); sass_vfs_delete(v); assert(archive_source.destroys==1);
#ifdef _WIN32
  v=vfs_with_options(0,0,"C:/",SASS_VFS_DUPLICATE_STRICT,NULL,NULL,false);
  archive=make_archive(archive_source.text);
  assert(v && sass_vfs_register(v,"relative",&file,load)==SASS_VFS_OK);
  assert(sass_vfs_exists(v,"C:/relative",&exists)==SASS_VFS_OK && exists);
  assert(sass_vfs_mount_hrx(v,"C:/",NULL,archive,&archive_source,reload_archive,destroy_archive_cookie)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"C:/member",&view)==SASS_VFS_OK && sass_vfs_get_view_data(view)[0]=='x');
  sass_vfs_release(view); sass_vfs_delete(v); assert(archive_source.destroys==2);
#endif
}
static enum SassVfsStatus ADDCALL retained_buffer(void* cookie, struct SassVfsBuffer* buffer) {
  char** returned=(char**)cookie; buffer->bytes=(char*)sass_alloc_memory(1);
  if (!buffer->bytes) return SASS_VFS_OUT_OF_MEMORY;
  *buffer->bytes='q'; *returned=buffer->bytes; buffer->length=1;
  buffer->release=NULL; buffer->release_cookie=NULL; return SASS_VFS_OK;
}
static enum SassVfsStatus ADDCALL failure_with_buffer(void* cookie, struct SassVfsBuffer* buffer) {
  (void)cookie; buffer->bytes=(char*)sass_alloc_memory(1); buffer->length=1;
  buffer->release=NULL; buffer->release_cookie=NULL;
  return buffer->bytes ? SASS_VFS_LOAD_FAILED : SASS_VFS_OUT_OF_MEMORY;
}
static void options_and_disk_sources(void) {
  char base[4096]; char *slash, *back; bool exists=false; int warnings=0;
  struct SassVfs* v=sass_vfs_create(); struct SassVfsView *a=NULL,*b=NULL;
  struct SassHrx* archive=make_archive("<===> _shared.scss\n$value: archive;\n");
  char* returned=NULL;
  Source x={"xx",2,0,0,SASS_VFS_OK}, y={"yyy",3,0,0,SASS_VFS_OK};
  assert(v && sass_vfs_get_byte_limit(v)==64u*1024u*1024u && sass_vfs_get_file_limit(v)==1024);
  assert(sass_vfs_get_duplicate_policy(v)==SASS_VFS_DUPLICATE_STRICT && !sass_vfs_get_disk_fallback(v));
  assert(sass_vfs_set_duplicate_policy(v,SASS_VFS_DUPLICATE_WARN)==SASS_VFS_INVALID_ARGUMENT);
  assert(sass_vfs_set_warning(v,duplicate_warning,&warnings)==SASS_VFS_OK);
  assert(sass_vfs_get_warning(v)==duplicate_warning && sass_vfs_get_warning_cookie(v)==&warnings);
  assert(sass_vfs_set_duplicate_policy(v,SASS_VFS_DUPLICATE_WARN)==SASS_VFS_OK);
  assert(sass_vfs_set_warning(v,NULL,NULL)==SASS_VFS_INVALID_ARGUMENT);
  assert(sass_vfs_set_duplicate_policy(v,SASS_VFS_DUPLICATE_STRICT)==SASS_VFS_OK);
  assert(sass_vfs_set_warning(v,NULL,NULL)==SASS_VFS_OK);
  assert(strlen(__FILE__)+40<sizeof(base)); strcpy(base,__FILE__);
  slash=strrchr(base,'/'); back=strrchr(base,'\\'); if (!slash || (back && back>slash)) slash=back;
  assert(slash); strcpy(slash+1,"spec-runner-fixtures");
  assert(sass_vfs_set_base(v,base)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"loose/input.scss",NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_set_base(v,NULL)==SASS_VFS_EXISTS);
  assert(sass_vfs_acquire(v,"loose/input.scss",&a)==SASS_VFS_OK && sass_vfs_get_view_length(a)>0);
  sass_vfs_release(a); assert(sass_vfs_discard(v,"loose/input.scss")==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"loose/input.scss",&a)==SASS_VFS_OK); sass_vfs_release(a);
  assert(sass_vfs_register(v,"not-present",NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"not-present",&a)==SASS_VFS_LOAD_FAILED && !a);
  assert(sass_vfs_register(v,"fail",NULL,failure_with_buffer)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"fail",&a)==SASS_VFS_LOAD_FAILED && !a);
  assert(sass_vfs_register(v,"retained",&returned,retained_buffer)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"retained",&a)==SASS_VFS_OK && sass_vfs_get_view_data(a)==returned);
  sass_vfs_release(a);
  assert(sass_vfs_mount_hrx(v,"virtual",NULL,archive,NULL,NULL,NULL)==SASS_VFS_INVALID_ARGUMENT);
  assert(sass_vfs_mount_hrx(v,"virtual", "shared-archive.hrx",archive,NULL,NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_discard(v,"virtual/_shared.scss")==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"virtual/_shared.scss",&a)==SASS_VFS_OK);
  assert(sass_vfs_get_view_length(a)==17 && memcmp(sass_vfs_get_view_data(a),"$value: archive;\n",17)==0);
  sass_vfs_release(a);
  assert(sass_vfs_register(v,"x",&x,load)==SASS_VFS_OK && sass_vfs_register(v,"y",&y,load)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"x",&a)==SASS_VFS_OK && sass_vfs_acquire(v,"y",&b)==SASS_VFS_OK);
  assert(sass_vfs_set_byte_limit(v,4)==SASS_VFS_PINNED && sass_vfs_get_byte_limit(v)==64u*1024u*1024u);
  assert(sass_vfs_set_file_limit(v,1)==SASS_VFS_PINNED && sass_vfs_get_file_limit(v)==1024);
  sass_vfs_release(b); assert(sass_vfs_set_byte_limit(v,2)==SASS_VFS_OK && sass_vfs_get_loaded_bytes(v)==2);
  assert(sass_vfs_set_file_limit(v,1)==SASS_VFS_OK && sass_vfs_get_loaded_files(v)==1);
  sass_vfs_release(a); assert(sass_vfs_set_byte_limit(v,0)==SASS_VFS_OK && sass_vfs_set_file_limit(v,0)==SASS_VFS_OK);
  assert(sass_vfs_set_disk_fallback(v,true)==SASS_VFS_OK && sass_vfs_get_disk_fallback(v));
  assert(sass_vfs_acquire(v,"loose/_other.scss",&a)==SASS_VFS_OK);
  assert(sass_vfs_set_disk_fallback(v,false)==SASS_VFS_PINNED && sass_vfs_get_disk_fallback(v));
  sass_vfs_release(a); assert(sass_vfs_set_disk_fallback(v,false)==SASS_VFS_OK);
  assert(sass_vfs_exists(v,"loose/_other.scss",&exists)==SASS_VFS_OK && !exists);
  sass_vfs_delete(v);
}
typedef struct { int releases; } ReleaseCounter;
typedef struct { const char* text; size_t length; int loads, releases; enum SassVfsStatus status; } CustomSource;
static void ADDCALL tracked_release(void* cookie, char* bytes, size_t length) {
  (void)length; ++((ReleaseCounter*)cookie)->releases; sass_free_memory(bytes);
}
static void ADDCALL custom_source_release(void* cookie, char* bytes, size_t length) {
  (void)length; ++((CustomSource*)cookie)->releases; sass_free_memory(bytes);
}
static enum SassVfsStatus ADDCALL load_custom(void* cookie, struct SassVfsBuffer* buffer) {
  CustomSource* source=(CustomSource*)cookie;
  buffer->bytes=NULL; buffer->length=0; buffer->release=NULL; buffer->release_cookie=NULL;
  ++source->loads;
  buffer->bytes=(char*)sass_alloc_memory(source->length ? source->length : 1);
  if (!buffer->bytes) return SASS_VFS_OUT_OF_MEMORY;
  if (source->length) memcpy(buffer->bytes,source->text,source->length);
  buffer->length=source->length; buffer->release=custom_source_release; buffer->release_cookie=source;
  return source->status;
}
static struct SassVfsBuffer owned_buffer(const char* text, size_t length, ReleaseCounter* release) {
  struct SassVfsBuffer buffer;
  buffer.bytes=(char*)sass_alloc_memory(length ? length : 1);
  assert(buffer.bytes);
  if (length) memcpy(buffer.bytes,text,length);
  buffer.length=length; buffer.release=tracked_release; buffer.release_cookie=release;
  return buffer;
}
static void preloaded_copy_take_and_permanent(void) {
  char source[]={'a','\0','b'}; struct SassVfs* v=vfs_with_limits(0,0);
  struct SassVfsView* view=NULL; ReleaseCounter original={0}, rejected={0}, replacement={0};
  struct SassVfsBuffer buffer, candidate;
  assert(v && sass_vfs_file_copy(v,"/copy",source,sizeof(source),NULL,NULL)==SASS_VFS_OK);
  source[0]='z';
  assert(sass_vfs_acquire(v,"/copy",&view)==SASS_VFS_OK);
  assert(sass_vfs_get_view_length(view)==3 && memcmp(sass_vfs_get_view_data(view),"a\0b",3)==0);
  sass_vfs_release(view);
  assert(sass_vfs_discard(v,"/copy")==SASS_VFS_INVALID_ARGUMENT);
  assert(sass_vfs_set_byte_limit(v,2)==SASS_VFS_LIMIT && sass_vfs_get_byte_limit(v)==0);
  assert(sass_vfs_get_loaded_bytes(v)==3 && sass_vfs_get_loaded_files(v)==1);
  assert(sass_vfs_set_duplicate_policy(v,SASS_VFS_DUPLICATE_ALLOW)==SASS_VFS_OK);
  buffer=owned_buffer("xy",2,&original);
  assert(sass_vfs_file_take(v,"/take",buffer,NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/take",&view)==SASS_VFS_OK);
  candidate=owned_buffer("n",1,&rejected);
  assert(sass_vfs_file_take(v,"/take",candidate,NULL,NULL)==SASS_VFS_PINNED && rejected.releases==0);
  tracked_release(&rejected,candidate.bytes,candidate.length);
  sass_vfs_release(view);
  candidate=owned_buffer("n",1,&replacement);
  assert(sass_vfs_file_take(v,"/take",candidate,NULL,NULL)==SASS_VFS_OK && original.releases==1);
  assert(sass_vfs_acquire(v,"/take",&view)==SASS_VFS_OK && sass_vfs_get_view_data(view)[0]=='n');
  sass_vfs_release(view); sass_vfs_delete(v);
  assert(original.releases==1 && replacement.releases==1);
}
static void failed_take_retains_ownership(void) {
  struct SassVfs* v=vfs_with_limits(1,1); ReleaseCounter duplicate={0}, limited={0};
  struct SassVfsBuffer buffer; bool exists=true;
  assert(v && sass_vfs_file_copy(v,"/same","x",1,NULL,NULL)==SASS_VFS_OK);
  buffer=owned_buffer("y",1,&duplicate);
  assert(sass_vfs_file_take(v,"/same",buffer,NULL,NULL)==SASS_VFS_EXISTS && duplicate.releases==0);
  tracked_release(&duplicate,buffer.bytes,buffer.length); assert(duplicate.releases==1);
  buffer=owned_buffer("zz",2,&limited);
  assert(sass_vfs_file_take(v,"/too-large",buffer,NULL,NULL)==SASS_VFS_LIMIT && limited.releases==0);
  tracked_release(&limited,buffer.bytes,buffer.length); assert(limited.releases==1);
  assert(sass_vfs_exists(v,"/too-large",&exists)==SASS_VFS_OK && !exists);
  assert(sass_vfs_get_loaded_bytes(v)==1 && sass_vfs_get_loaded_files(v)==1);
  sass_vfs_delete(v);
}
static void custom_loader_release_and_eviction(void) {
  struct SassVfs* v=vfs_with_limits(2,1); CustomSource source={"xy",2,0,0,SASS_VFS_OK};
  Source other={"o",1,0,0,SASS_VFS_OK}; struct SassVfsView *view=NULL,*blocked=NULL;
  assert(v && sass_vfs_register(v,"/provider",&source,load_custom)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/other",&other,load)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/provider",&view)==SASS_VFS_OK && source.loads==1 && source.releases==0);
  assert(sass_vfs_acquire(v,"/other",&blocked)==SASS_VFS_LIMIT && !blocked);
  assert(sass_vfs_discard(v,"/provider")==SASS_VFS_PINNED && source.releases==0);
  sass_vfs_release(view);
  assert(sass_vfs_acquire(v,"/other",&view)==SASS_VFS_OK && source.releases==1); sass_vfs_release(view);
  assert(sass_vfs_acquire(v,"/provider",&view)==SASS_VFS_OK && source.loads==2 && source.releases==1); sass_vfs_release(view);
  source.status=SASS_VFS_LOAD_FAILED;
  assert(sass_vfs_discard(v,"/provider")==SASS_VFS_OK && source.releases==2);
  assert(sass_vfs_acquire(v,"/provider",&view)==SASS_VFS_LOAD_FAILED && !view && source.releases==3);
  sass_vfs_delete(v); assert(source.releases==3);
}
static void permanent_capacity_is_atomic(void) {
  struct SassVfs* v=vfs_with_limits(0,0); CustomSource reload={"zz",2,0,0,SASS_VFS_OK};
  struct SassVfsView* view=NULL; bool exists=true;
  assert(v && sass_vfs_file_copy(v,"/permanent","pp",2,NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/reload",&reload,load_custom)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/reload",&view)==SASS_VFS_OK); sass_vfs_release(view);
  assert(sass_vfs_set_byte_limit(v,1)==SASS_VFS_LIMIT && sass_vfs_get_byte_limit(v)==0);
  assert(sass_vfs_get_loaded_bytes(v)==4 && sass_vfs_get_loaded_files(v)==2 && reload.releases==0);
  assert(sass_vfs_acquire(v,"/reload",&view)==SASS_VFS_OK && reload.loads==1); sass_vfs_release(view);
  assert(sass_vfs_set_byte_limit(v,3)==SASS_VFS_OK && sass_vfs_get_loaded_bytes(v)==2 && reload.releases==1);
  assert(sass_vfs_file_copy(v,"/too-large","abc",3,NULL,NULL)==SASS_VFS_LIMIT);
  assert(sass_vfs_exists(v,"/too-large",&exists)==SASS_VFS_OK && !exists);
  assert(sass_vfs_get_loaded_bytes(v)==2 && sass_vfs_get_loaded_files(v)==1);
  sass_vfs_delete(v); assert(reload.releases==1);
}
static void preloaded_take_reloads(void) {
  struct SassVfs* v=vfs_with_limits(2,1); ReleaseCounter initial={0};
  CustomSource reload={"xy",2,0,0,SASS_VFS_OK}; Source other={"o",1,0,0,SASS_VFS_OK};
  struct SassVfsBuffer buffer=owned_buffer("aa",2,&initial); struct SassVfsView* view=NULL;
  assert(v && sass_vfs_file_take(v,"/preloaded",buffer,&reload,load_custom)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/other",&other,load)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/preloaded",&view)==SASS_VFS_OK && reload.loads==0);
  assert(memcmp(sass_vfs_get_view_data(view),"aa",2)==0); sass_vfs_release(view);
  assert(sass_vfs_acquire(v,"/other",&view)==SASS_VFS_OK && initial.releases==1); sass_vfs_release(view);
  assert(sass_vfs_acquire(v,"/preloaded",&view)==SASS_VFS_OK && reload.loads==1);
  assert(memcmp(sass_vfs_get_view_data(view),"xy",2)==0); sass_vfs_release(view);
  sass_vfs_delete(v); assert(initial.releases==1 && reload.releases==1);
}
static void permanent_file_limit_is_atomic(void) {
  struct SassVfs* v=vfs_with_limits(0,1); bool exists=true;
  assert(v && sass_vfs_file_copy(v,"/permanent-a","a",1,NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_file_copy(v,"/permanent-b","b",1,NULL,NULL)==SASS_VFS_LIMIT);
  assert(sass_vfs_exists(v,"/permanent-b",&exists)==SASS_VFS_OK && !exists);
  assert(sass_vfs_get_file_limit(v)==1 && sass_vfs_get_loaded_files(v)==1 && sass_vfs_get_loaded_bytes(v)==1);
  sass_vfs_delete(v);
}
static void failed_preload_does_not_evict(void) {
  struct SassVfs* v=vfs_with_limits(3,2); CustomSource reload={"r",1,0,0,SASS_VFS_OK};
  ReleaseCounter rejected={0}; struct SassVfsBuffer buffer=owned_buffer("zz",2,&rejected);
  struct SassVfsView* view=NULL;
  assert(v && sass_vfs_file_copy(v,"/permanent","pp",2,NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/reload",&reload,load_custom)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/reload",&view)==SASS_VFS_OK); sass_vfs_release(view);
  assert(sass_vfs_file_take(v,"/new",buffer,NULL,NULL)==SASS_VFS_LIMIT && rejected.releases==0);
  assert(sass_vfs_get_loaded_bytes(v)==3 && sass_vfs_get_loaded_files(v)==2 && reload.releases==0);
  assert(sass_vfs_acquire(v,"/reload",&view)==SASS_VFS_OK && reload.loads==1 && reload.releases==0);
  sass_vfs_release(view); tracked_release(&rejected,buffer.bytes,buffer.length);
  sass_vfs_delete(v); assert(rejected.releases==1 && reload.releases==1);
}
static enum SassVfsStatus ADDCALL borrowed_load(void* cookie, struct SassVfsContent* output) {
  Source* source=(Source*)cookie; ++source->loads;
  output->bytes=source->data; output->length=source->length;
  output->ownership=SASS_VFS_BUFFER_BORROWED;
  return source->status;
}
static enum SassVfsStatus ADDCALL owned_content_load(void* cookie, struct SassVfsContent* output) {
  CustomSource* source=(CustomSource*)cookie;
  char* data=(char*)sass_alloc_memory(source->length ? source->length : 1);
  ++source->loads;
  if (!data) return SASS_VFS_OUT_OF_MEMORY;
  memcpy(data,source->text,source->length);
  output->bytes=data; output->length=source->length; output->ownership=SASS_VFS_BUFFER_OWNED;
  output->release=custom_source_release; output->release_cookie=source;
  return source->status;
}
static void borrowed_compilation_and_owned_load(void) {
  const char code[]={'a','{','v',':','1','}'};
  CustomSource owned={"data",4,0,0,SASS_VFS_LOAD_FAILED};
  struct SassVfs* v=vfs_with_limits(0,0); struct SassVfsView* view=NULL;
  struct SassCompiler* compiler=sass_make_compiler(); struct SassImport* input;
  assert(v && compiler);
  assert(sass_vfs_file_borrow(v,"/input.scss",code,sizeof(code),NULL,NULL)==SASS_VFS_OK);
  assert(sass_compiler_set_vfs(compiler,v)==SASS_VFS_OK);
  input=sass_make_file_import("/input.scss"); assert(input);
  sass_compiler_set_entry_point(compiler,input); sass_delete_import(input);
  sass_compiler_set_suppress_stderr(compiler,true); sass_compiler_parse(compiler);
  sass_compiler_compile(compiler); sass_compiler_render(compiler);
  assert(sass_compiler_get_status(compiler)==0 && strstr(sass_compiler_get_output_string(compiler),"v: 1"));
  sass_delete_compiler(compiler);
  assert(sass_vfs_register_content_loader(v,"/owned",&owned,owned_content_load)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/owned",&view)==SASS_VFS_LOAD_FAILED && owned.releases==1);
  owned.status=SASS_VFS_OK;
  assert(sass_vfs_acquire(v,"/owned",&view)==SASS_VFS_OK && owned.releases==1);
  sass_vfs_release(view); assert(sass_vfs_discard(v,"/owned")==SASS_VFS_OK && owned.releases==2);
  sass_vfs_delete(v); assert(owned.releases==2 && code[0]=='a');
}
static void borrowed_content_and_loaders(void) {
  char content[]={'a',0,'b'}; Source reload={"xy",2,0,0,SASS_VFS_OK};
  struct SassVfs* v=vfs_with_limits(3,1); struct SassVfsView* view=NULL;
  assert(v && sass_vfs_file_borrow(v,"/a",content,sizeof(content),NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_get_loaded_bytes(v)==3 && sass_vfs_get_loaded_files(v)==1);
  assert(sass_vfs_acquire(v,"/a",&view)==SASS_VFS_OK);
  assert(sass_vfs_get_view_data(view)==content && sass_vfs_get_view_length(view)==3);
  assert(sass_vfs_set_duplicate_policy(v,SASS_VFS_DUPLICATE_ALLOW)==SASS_VFS_OK);
  assert(sass_vfs_file_borrow(v,"/a","z",1,NULL,NULL)==SASS_VFS_PINNED);
  assert(sass_vfs_discard(v,"/a")==SASS_VFS_PINNED);
  sass_vfs_release(view);
  assert(sass_vfs_discard(v,"/a")==SASS_VFS_INVALID_ARGUMENT);
  assert(sass_vfs_file_borrow(v,"/b","z",1,NULL,NULL)==SASS_VFS_LIMIT);
  assert(sass_vfs_register_content_loader(v,"/a",&reload,borrowed_load)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/a",&view)==SASS_VFS_OK && reload.loads==1);
  assert(sass_vfs_get_view_data(view)==reload.data && sass_vfs_get_view_length(view)==2);
  sass_vfs_release(view); assert(sass_vfs_discard(v,"/a")==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/a",&view)==SASS_VFS_OK && reload.loads==2);
  sass_vfs_release(view); sass_vfs_delete(v);
  assert(memcmp(content,"a\0b",3)==0 && memcmp(reload.data,"xy",2)==0);
}
static void parent_overlay_resolution(void) {
  Source a={"a",1,0,0,SASS_VFS_OK}, b={"b",1,0,0,SASS_VFS_OK};
  Source bad={"",0,0,0,SASS_VFS_LOAD_FAILED};
  struct SassVfs *root=vfs_with_limits(0,1), *middle=vfs_with_limits(0,0), *child=vfs_with_limits(1,1);
  struct SassVfsView *view=NULL, *other=NULL; bool exists=false; char path[4096];
  assert(root && middle && child);
  assert(sass_vfs_set_base(root,"/other-root")==SASS_VFS_OK);
  assert(sass_vfs_set_base(middle,"/other-middle")==SASS_VFS_OK);
  assert(sass_vfs_set_base(child,"/overlay")==SASS_VFS_OK);
  assert(sass_vfs_set_parent(NULL,root)==SASS_VFS_INVALID_ARGUMENT);
  assert(sass_vfs_get_parent(NULL)==NULL && sass_vfs_get_parent(child)==NULL);
  assert(sass_vfs_set_parent(child,child)==SASS_VFS_INVALID_ARGUMENT);
  assert(sass_vfs_set_parent(middle,root)==SASS_VFS_OK);
  assert(sass_vfs_set_parent(child,middle)==SASS_VFS_OK && sass_vfs_get_parent(child)==middle);
  assert(sass_vfs_set_parent(root,child)==SASS_VFS_INVALID_ARGUMENT);
  assert(sass_vfs_get_parent(root)==NULL);
  assert(strlen(sass_vfs_get_base(child))+20<sizeof(path));
  sprintf(path,"%s/a",sass_vfs_get_base(child));
  assert(sass_vfs_register(root,path,&a,load)==SASS_VFS_OK);
  sprintf(path,"%s/b",sass_vfs_get_base(child));
  assert(sass_vfs_register(root,path,&b,load)==SASS_VFS_OK);
  assert(sass_vfs_register(root,"relative",&b,load)==SASS_VFS_OK);
  assert(sass_vfs_exists(child,"relative",&exists)==SASS_VFS_OK && !exists);
  assert(sass_vfs_exists(child,"a",&exists)==SASS_VFS_OK && exists && a.loads==0);
  assert(sass_vfs_acquire(child,"a",&view)==SASS_VFS_OK && sass_vfs_get_view_data(view)[0]=='a');
  assert(sass_vfs_get_loaded_files(child)==0 && sass_vfs_get_loaded_bytes(root)==1);
  assert(sass_vfs_discard(child,"a")==SASS_VFS_PINNED);
  assert(sass_vfs_acquire(child,"b",&other)==SASS_VFS_LIMIT && !other);
  sass_vfs_release(view); view=NULL;
  assert(sass_vfs_acquire(child,"b",&view)==SASS_VFS_OK && b.loads==2);
  sass_vfs_release(view); view=NULL;
  assert(sass_vfs_discard(child,"b")==SASS_VFS_OK && sass_vfs_get_loaded_files(root)==0);
  assert(sass_vfs_file_copy(child,"a","c",1,NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_acquire(child,"a",&view)==SASS_VFS_OK && sass_vfs_get_view_data(view)[0]=='c');
  sass_vfs_release(view); view=NULL;
  assert(sass_vfs_register(child,"b",&bad,load)==SASS_VFS_OK);
  assert(sass_vfs_acquire(child,"b",&view)==SASS_VFS_LOAD_FAILED && !view && b.loads==2 && bad.loads==1);
  assert(sass_vfs_set_parent(child,NULL)==SASS_VFS_EXISTS);
  sass_vfs_delete(child); sass_vfs_delete(middle); sass_vfs_delete(root);
}
static void parent_overlay_disk_fallback(void) {
  char base[4096], path[4096]; char *slash, *back;
  Source grand={"grand",5,0,0,SASS_VFS_OK}, parent={"parent",6,0,0,SASS_VFS_OK};
  struct SassVfs *root, *middle, *child; struct SassVfsView *disk=NULL,*view=NULL; bool exists=false;
  assert(strlen(__FILE__)+40<sizeof(base)); strcpy(base,__FILE__);
  slash=strrchr(base,'/'); back=strrchr(base,'\\'); if (!slash || (back && back>slash)) slash=back;
  assert(slash); strcpy(slash+1,"spec-runner-fixtures/loose");
  root=vfs_with_limits(0,0); middle=vfs_with_limits(0,0);
  child=vfs_with_options(0,0,base,SASS_VFS_DUPLICATE_STRICT,NULL,NULL,false);
  assert(root && middle && child);
  assert(sass_vfs_set_parent(middle,root)==SASS_VFS_OK && sass_vfs_set_parent(child,middle)==SASS_VFS_OK);
  assert(sass_vfs_set_disk_fallback(middle,true)==SASS_VFS_OK);
  assert(sass_vfs_exists(child,"input.scss",&exists)==SASS_VFS_OK && !exists);
  assert(sass_vfs_acquire(child,"input.scss",&view)==SASS_VFS_NOT_FOUND && !view);
  assert(strlen(sass_vfs_get_base(child))+20<sizeof(path)); sprintf(path,"%s/input.scss",sass_vfs_get_base(child));
  assert(sass_vfs_acquire(middle,path,&disk)==SASS_VFS_OK); sass_vfs_release(disk); disk=NULL;
  assert(sass_vfs_register(root,path,&grand,load)==SASS_VFS_OK);
  assert(sass_vfs_acquire(child,"input.scss",&view)==SASS_VFS_OK && sass_vfs_get_view_length(view)==5);
  sass_vfs_release(view); view=NULL;
  sass_vfs_delete(child); sass_vfs_delete(middle); sass_vfs_delete(root);
  root=vfs_with_limits(0,0); child=vfs_with_options(0,0,base,SASS_VFS_DUPLICATE_STRICT,NULL,NULL,true);
  assert(root && child && sass_vfs_set_parent(child,root)==SASS_VFS_OK);
  assert(sass_vfs_acquire(child,"input.scss",&disk)==SASS_VFS_OK);
  assert(sass_vfs_register(root,path,&parent,load)==SASS_VFS_OK);
  assert(sass_vfs_acquire(child,"input.scss",&view)==SASS_VFS_OK && sass_vfs_get_view_length(view)==6);
  assert(memcmp(sass_vfs_get_view_data(view),"parent",6)==0);
  assert(sass_vfs_discard(child,"input.scss")==SASS_VFS_PINNED);
  sass_vfs_release(view); sass_vfs_release(disk);
  assert(sass_vfs_discard(child,"input.scss")==SASS_VFS_OK);
  sass_vfs_delete(child); sass_vfs_delete(root);
}
static void parent_overlay_compiler(void) {
  struct SassVfs *root=vfs_with_limits(0,0), *child=vfs_with_limits(0,0), *empty=vfs_with_limits(0,0);
  struct SassCompiler* c=sass_make_compiler(); struct SassImport* in;
  assert(root && child && empty && c && sass_vfs_set_parent(child,root)==SASS_VFS_OK);
  assert(sass_vfs_file_copy(root,"/virtual/_module.scss","$v: 42;",7,NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_file_copy(root,"/virtual/_legacy.scss","b {x: 1}",8,NULL,NULL)==SASS_VFS_OK);
  assert(sass_compiler_set_vfs(c,child)==SASS_VFS_OK);
  assert(sass_vfs_set_parent(root,empty)==SASS_VFS_EXISTS);
  assert(sass_vfs_set_parent(child,NULL)==SASS_VFS_EXISTS);
  in=test_content_import("@use 'module'; @import 'legacy'; a {v: module.$v}","/virtual/input.scss");
  assert(in); sass_compiler_set_entry_point(c,in); sass_delete_import(in); sass_compiler_set_suppress_stderr(c,true);
  sass_compiler_parse(c); sass_compiler_compile(c); sass_compiler_render(c);
  assert(sass_compiler_get_status(c)==0 && strstr(sass_compiler_get_output_string(c),"42"));
  assert(strstr(sass_compiler_get_output_string(c),"x: 1")); sass_delete_compiler(c);
  sass_vfs_delete(child); sass_vfs_delete(root);
  root=vfs_with_limits(0,0); child=vfs_with_limits(0,0); c=sass_make_compiler();
  assert(root && child && c && sass_vfs_set_parent(child,root)==SASS_VFS_OK);
  assert(sass_compiler_set_vfs(c,child)==SASS_VFS_OK);
  assert(sass_compiler_set_vfs(c,NULL)==SASS_VFS_OK);
  assert(sass_vfs_set_parent(root,empty)==SASS_VFS_EXISTS);
  assert(sass_vfs_set_parent(child,NULL)==SASS_VFS_EXISTS);
  sass_delete_compiler(c); sass_vfs_delete(child); sass_vfs_delete(root); sass_vfs_delete(empty);
}
static void parent_overlay_ambiguity(void) {
  int use;
  for (use=0; use<2; ++use) {
    struct SassVfs *root=vfs_with_limits(0,0), *child=vfs_with_limits(0,0);
    struct SassCompiler* c=sass_make_compiler(); struct SassImport* in;
    assert(root && child && c && sass_vfs_set_parent(child,root)==SASS_VFS_OK);
    assert(sass_vfs_file_copy(root,"/virtual/_part.scss","a {x: 1}",8,NULL,NULL)==SASS_VFS_OK);
    assert(sass_vfs_file_copy(child,"/virtual/part.scss","b {x: 2}",8,NULL,NULL)==SASS_VFS_OK);
    assert(sass_compiler_set_vfs(c,child)==SASS_VFS_OK);
    in=test_content_import(use ? "@use 'part';" : "@import 'part';","/virtual/input.scss");
    assert(in); sass_compiler_set_entry_point(c,in); sass_delete_import(in); sass_compiler_set_suppress_stderr(c,true);
    sass_compiler_parse(c); if (!sass_compiler_get_status(c)) sass_compiler_compile(c);
    assert(sass_compiler_get_status(c)!=0);
    assert(strstr(sass_error_get_formatted(sass_compiler_get_error(c)),"not clear which file to import"));
    sass_delete_compiler(c); sass_vfs_delete(child); sass_vfs_delete(root);
  }
}
static struct SassValue* policy_read_callback(struct SassValue* args, struct SassCompiler* c, void* cookie) {
  struct SassVfsBuffer buffer; (void)args;
  assert(sass_compiler_read_file(c,"/virtual/binary",&buffer)==SASS_VFS_OK);
  assert(buffer.length==3 && !memcmp(buffer.bytes,"a\0b",3)); sass_free_memory(buffer.bytes);
  assert(sass_compiler_read_file(c,(const char*)cookie,&buffer)==SASS_VFS_DENIED && !buffer.bytes);
  return sass_make_number(3, "");
}
static void policy_work_directory(void) {
  struct SassVfs* vfs=vfs_with_limits(0,0);
  struct SassCompiler* c=sass_make_compiler(); struct SassVfsBuffer buffer;
  struct SassImport* in;
  assert(vfs && c);
  assert(sass_vfs_file_copy(vfs,"/virtual/first/data","first",5,NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_file_copy(vfs,"/virtual/second/data","second",6,NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_file_copy(vfs,"/virtual/second/_part.scss","a {x: 2}",8,NULL,NULL)==SASS_VFS_OK);
  assert(sass_compiler_set_vfs(c,vfs)==SASS_VFS_OK);
  sass_compiler_set_work_directory(c,"/virtual/first");
  assert(sass_compiler_set_read_policy(c,SASS_READ_VIRTUAL_ONLY)==SASS_VFS_OK);
  assert(sass_compiler_read_file(c,"data",&buffer)==SASS_VFS_OK && buffer.length==5 && !memcmp(buffer.bytes,"first",5));
  sass_free_memory(buffer.bytes);
  sass_compiler_set_work_directory(c,"/virtual/second");
  assert(sass_compiler_read_file(c,"data",&buffer)==SASS_VFS_OK && buffer.length==6 && !memcmp(buffer.bytes,"second",6));
  sass_free_memory(buffer.bytes);
  sass_compiler_add_include_paths(c,".");
  in=test_content_import("@import 'part';","/elsewhere/input.scss");
  assert(in); sass_compiler_set_entry_point(c,in); sass_delete_import(in); sass_compiler_set_suppress_stderr(c,true);
  sass_compiler_parse(c); sass_compiler_compile(c); sass_compiler_render(c);
  assert(sass_compiler_get_status(c)==0 && strstr(sass_compiler_get_output_string(c),"x: 2"));
  sass_delete_compiler(c); sass_vfs_delete(vfs);
}
static void no_filesystem_disk_imports(void) {
  char base[4096]; char *slash, *back; int use, restricted;
  assert(strlen(__FILE__)+40<sizeof(base)); strcpy(base,__FILE__);
  slash=strrchr(base,'/'); back=strrchr(base,'\\'); if (!slash || (back && back>slash)) slash=back;
  assert(slash); strcpy(slash+1,"spec-runner-fixtures/loose");
  for (use=0; use<2; ++use) for (restricted=0; restricted<2; ++restricted) {
    struct SassCompiler* c=sass_make_compiler(); struct SassImport* in;
    assert(c); sass_compiler_set_suppress_stderr(c,true);
    if (restricted) assert(sass_compiler_set_no_filesystem(c)==SASS_VFS_OK);
    sass_compiler_add_include_paths(c,base);
    in=test_content_import(use ? "@use 'other'; a {v: other.$value}" : "@import 'other'; a {v: $value}","/virtual/input.scss");
    assert(in); sass_compiler_set_entry_point(c,in); sass_delete_import(in);
    sass_compiler_parse(c); sass_compiler_compile(c); sass_compiler_render(c);
    if (restricted) assert(sass_compiler_get_status(c)!=0);
    else assert(sass_compiler_get_status(c)==0 && strstr(sass_compiler_get_output_string(c),"v: c"));
    sass_delete_compiler(c);
  }
}
static void compiler_no_filesystem(void) {
  const char* css="policy-no-filesystem-test.css";
  const char* map="policy-no-filesystem-test.css.map";
  struct SassVfs* v=vfs_with_limits(0,0); struct SassCompiler* c;
  struct SassImport* in; struct SassVfsBuffer buffer; FILE* f;
  assert(v && sass_vfs_set_disk_fallback(v,true)==SASS_VFS_OK);
  assert(sass_vfs_file_copy(v,"/virtual/_part.scss","$v: 42;",7,NULL,NULL)==SASS_VFS_OK);
  c=sass_make_compiler(); assert(c && sass_compiler_set_vfs(c,v)==SASS_VFS_OK);
  assert(sass_compiler_set_no_filesystem(c)==SASS_VFS_OK);
  assert(sass_compiler_set_vfs(c,NULL)==SASS_VFS_INVALID_ARGUMENT);
  assert(sass_compiler_read_file(c,__FILE__,&buffer)==SASS_VFS_NOT_FOUND && !buffer.bytes);
  in=test_content_import("@use 'part'; a {v: part.$v}","/virtual/input.scss");
  assert(in); sass_compiler_set_entry_point(c,in); sass_delete_import(in);
  sass_compiler_set_output_path(c,css); sass_compiler_set_srcmap_mode(c,SASS_SRCMAP_CREATE);
  sass_compiler_set_srcmap_path(c,map);
  f=fopen(css,"rb"); assert(!f); f=fopen(map,"rb"); assert(!f);
  sass_compiler_parse(c); sass_compiler_compile(c); sass_compiler_render(c);
  assert(sass_compiler_get_status(c)==0 && strstr(sass_compiler_get_output_string(c),"42"));
  assert(sass_compiler_get_srcmap_string(c));
  sass_compiler_write_srcmap(c);
  assert(sass_compiler_get_status(c)!=0 && strstr(sass_error_get_string(sass_compiler_get_error(c)),"source-map output denied"));
  f=fopen(map,"rb"); assert(!f); sass_delete_compiler(c);
  c=sass_make_compiler(); assert(c && sass_compiler_set_no_filesystem(c)==SASS_VFS_OK);
  in=test_content_import("a {x: 1}","/virtual/input.scss"); assert(in);
  sass_compiler_set_entry_point(c,in); sass_delete_import(in); sass_compiler_set_output_path(c,css);
  assert(sass_compiler_execute(c)!=0);
  assert(strstr(sass_error_get_string(sass_compiler_get_error(c)),"output denied"));
  f=fopen(css,"rb"); assert(!f); sass_delete_compiler(c);
  c=sass_make_compiler(); assert(c && sass_compiler_set_no_filesystem(c)==SASS_VFS_OK);
  in=test_content_import("@use 'missing';","/virtual/input.scss"); assert(in);
  sass_compiler_set_entry_point(c,in); sass_delete_import(in); sass_compiler_set_output_path(c,css);
  assert(sass_compiler_execute(c)!=0);
  assert(!strstr(sass_error_get_string(sass_compiler_get_error(c)),"output denied"));
  f=fopen(css,"rb"); assert(!f); sass_delete_compiler(c);
  c=sass_make_compiler(); assert(c && sass_compiler_set_no_filesystem(c)==SASS_VFS_OK);
  in=test_content_import("a {x: 1}","/virtual/input.scss"); assert(in);
  sass_compiler_set_entry_point(c,in); sass_delete_import(in);
  sass_compiler_parse(c); sass_compiler_compile(c); sass_compiler_render(c);
  sass_compiler_write_output(c);
  assert(sass_compiler_get_status(c)!=0 && strstr(sass_error_get_string(sass_compiler_get_error(c)),"output denied"));
  sass_delete_compiler(c); sass_vfs_delete(v);
  c=sass_make_compiler(); assert(c); sass_compiler_write_srcmap(c);
  assert(sass_compiler_set_no_filesystem(c)==SASS_VFS_INVALID_ARGUMENT); sass_delete_compiler(c);
  c=sass_make_compiler(); assert(c); sass_compiler_add_include_paths(c,"/virtual");
  assert(sass_compiler_set_no_filesystem(c)==SASS_VFS_INVALID_ARGUMENT); sass_delete_compiler(c);
}
static void compiler_virtual_only_policy(void) {
  char base[4096], physical[4096]; char *slash, *back;
  struct SassVfs *parent=vfs_with_limits(0,0), *child; struct SassVfsView* view=NULL;
  struct SassCompiler* c; struct SassImport* in; struct SassVfsBuffer buffer;
  struct SassHrx* archive; char *found;
  assert(strlen(__FILE__)+40<sizeof(base)); strcpy(base,__FILE__);
  slash=strrchr(base,'/'); back=strrchr(base,'\\'); if (!slash || (back && back>slash)) slash=back;
  assert(slash); strcpy(slash+1,"spec-runner-fixtures/loose");
  child=vfs_with_options(0,0,base,SASS_VFS_DUPLICATE_STRICT,NULL,NULL,true);
  assert(parent && child && sass_vfs_set_parent(child,parent)==SASS_VFS_OK);
  assert(strlen(sass_vfs_get_base(child))+30<sizeof(physical));
  sprintf(physical,"%s/input.scss",sass_vfs_get_base(child));
  /* Populate fallback and inherited disk-backed caches before attaching. */
  assert(sass_vfs_acquire(child,"_other.scss",&view)==SASS_VFS_OK); sass_vfs_release(view); view=NULL;
  assert(sass_vfs_register(parent,physical,NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_acquire(parent,physical,&view)==SASS_VFS_OK); sass_vfs_release(view); view=NULL;
  assert(sass_vfs_file_copy(parent,"/virtual/binary","a\0b",3,NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_file_copy(parent,"/virtual/empty",NULL,0,NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_file_copy(parent,"/virtual/_legacy.scss","b {x: 1}",8,NULL,NULL)==SASS_VFS_OK);
  assert(sass_vfs_file_copy(parent,"/virtual/_module.scss","$v: 42;",7,NULL,NULL)==SASS_VFS_OK);
  archive=make_archive("<=> a.scss\na {x: 1}");
  assert(sass_vfs_mount_hrx(parent,"/disk-archive",physical,archive,NULL,NULL,NULL)==SASS_VFS_OK);
  c=sass_make_compiler(); assert(c && sass_compiler_set_vfs(c,child)==SASS_VFS_OK);
  assert(sass_compiler_set_read_policy(c,SASS_READ_VIRTUAL_ONLY)==SASS_VFS_OK);
  assert(sass_compiler_set_read_policy(c,SASS_READ_VIRTUAL_ONLY)==SASS_VFS_INVALID_ARGUMENT);
  assert(sass_compiler_set_vfs(c,NULL)==SASS_VFS_INVALID_ARGUMENT);
  assert(sass_compiler_read_file(c,"/virtual/binary",&buffer)==SASS_VFS_OK);
  assert(buffer.bytes && buffer.length==3 && !memcmp(buffer.bytes,"a\0b",3)); sass_free_memory(buffer.bytes);
  assert(sass_compiler_read_file(c,"/virtual/empty",&buffer)==SASS_VFS_OK && buffer.bytes && !buffer.length);
  sass_free_memory(buffer.bytes);
  assert(sass_compiler_read_file(c,physical,&buffer)==SASS_VFS_DENIED && !buffer.bytes && !buffer.length);
  assert(sass_compiler_read_file(c,"_other.scss",&buffer)==SASS_VFS_NOT_FOUND && !buffer.bytes);
  assert(sass_compiler_read_file(c,"/disk-archive/a.scss",&buffer)==SASS_VFS_DENIED && !buffer.bytes);
  assert(sass_vfs_discard(parent,"/disk-archive/a.scss")==SASS_VFS_OK);
  assert(sass_compiler_read_file(c,"/disk-archive/a.scss",&buffer)==SASS_VFS_DENIED && !buffer.bytes);
  sass_compiler_set_work_directory(c,base); sass_compiler_add_include_paths(c,base);
  found=sass_compiler_find_file("input.scss",c); assert(!found);
  found=sass_compiler_find_include("other",c); assert(!found);
  { struct SassFunction* fn=sass_make_function("read-policy-test()",policy_read_callback,physical);
    assert(fn); sass_compiler_add_custom_function(c,fn); }
  in=test_content_import("@use 'module'; @import 'legacy'; a {v: module.$v; size: read-policy-test()}","/virtual/input.scss");
  assert(in); sass_compiler_set_entry_point(c,in); sass_delete_import(in); sass_compiler_set_suppress_stderr(c,true);
  sass_compiler_parse(c); sass_compiler_compile(c); sass_compiler_render(c);
  assert(sass_compiler_get_status(c)==0 && strstr(sass_compiler_get_output_string(c),"42"));
  assert(strstr(sass_compiler_get_output_string(c),"size: 3"));
  assert(strstr(sass_compiler_get_output_string(c),"x: 1"));
  sass_delete_compiler(c);
  c=sass_make_compiler(); assert(c && sass_compiler_set_vfs(c,child)==SASS_VFS_OK);
  assert(sass_compiler_set_read_policy(c,SASS_READ_VIRTUAL_ONLY)==SASS_VFS_OK);
  in=sass_make_file_import(physical); assert(in); sass_compiler_set_entry_point(c,in); sass_delete_import(in);
  sass_compiler_set_suppress_stderr(c,true); sass_compiler_parse(c);
  assert(sass_compiler_get_status(c)!=0);
  assert(strstr(sass_error_get_formatted(sass_compiler_get_error(c)),"read denied"));
  sass_delete_compiler(c); sass_vfs_delete(child); sass_vfs_delete(parent);
  c=sass_make_compiler(); assert(c);
  assert(sass_compiler_read_file(c,physical,&buffer)==SASS_VFS_OK && buffer.bytes && buffer.length);
  sass_free_memory(buffer.bytes);
  assert(sass_compiler_set_read_policy(c,SASS_READ_VIRTUAL_ONLY)==SASS_VFS_INVALID_ARGUMENT);
  sass_delete_compiler(c);
  c=sass_make_compiler(); assert(c && sass_compiler_set_read_policy(c,SASS_READ_VIRTUAL_ONLY)==SASS_VFS_OK);
  assert(sass_compiler_read_file(c,physical,&buffer)==SASS_VFS_NOT_FOUND && !buffer.bytes);
  sass_delete_compiler(c);
  c=sass_make_compiler(); assert(c); found=sass_compiler_find_file("does-not-exist",c); assert(!found);
  assert(sass_compiler_set_read_policy(c,SASS_READ_VIRTUAL_ONLY)==SASS_VFS_INVALID_ARGUMENT); sass_delete_compiler(c);
}
int main(void) { TEST_BEGIN(); TEST_RUN(no_filesystem_disk_imports()); TEST_RUN(compiler_no_filesystem()); TEST_RUN(policy_work_directory()); TEST_RUN(compiler_virtual_only_policy()); TEST_RUN(parent_overlay_resolution()); TEST_RUN(parent_overlay_disk_fallback()); TEST_RUN(parent_overlay_compiler()); TEST_RUN(parent_overlay_ambiguity()); TEST_RUN(borrowed_content_and_loaders()); TEST_RUN(borrowed_compilation_and_owned_load()); TEST_RUN(cache_and_pins()); TEST_RUN(limits_and_failure()); TEST_RUN(compile_virtual()); TEST_RUN(pinned_limit_and_lru()); TEST_RUN(direct_content_and_disk_isolation()); TEST_RUN(compiler_reports_cache_failure()); TEST_RUN(registration_base_and_collisions()); TEST_RUN(disk_fallback()); TEST_RUN(archive_backing()); TEST_RUN(archive_collisions()); TEST_RUN(archive_limits_and_replacement()); TEST_RUN(filesystem_roots()); TEST_RUN(options_and_disk_sources()); TEST_RUN(preloaded_copy_take_and_permanent()); TEST_RUN(failed_take_retains_ownership()); TEST_RUN(custom_loader_release_and_eviction()); TEST_RUN(permanent_capacity_is_atomic()); TEST_RUN(preloaded_take_reloads()); TEST_RUN(permanent_file_limit_is_atomic()); TEST_RUN(failed_preload_does_not_evict()); return TEST_END(); }

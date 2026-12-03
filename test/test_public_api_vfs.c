#include "test.h"
#include <sass.h>
#include <string.h>
#include <stdlib.h>

typedef struct { const char* data; size_t length; int loads, releases; enum SassVfsStatus status; } Source;
static enum SassVfsStatus ADDCALL load(void* cookie, const char** bytes, size_t* length) {
  Source* s = (Source*)cookie; char* copy;
  ++s->loads; if (s->status != SASS_VFS_OK) return s->status;
  copy = (char*)malloc(s->length ? s->length : 1); if (!copy) return SASS_VFS_OUT_OF_MEMORY;
  memcpy(copy, s->data, s->length); *bytes = copy; *length = s->length; return SASS_VFS_OK;
}
static void ADDCALL release(void* cookie, const char* bytes, size_t length) {
  Source* s = (Source*)cookie; (void)length; ++s->releases; free((void*)bytes);
}
static void cache_and_pins(void) {
  Source a = {"a\0b",3,0,0,SASS_VFS_OK}, b = {"bb",2,0,0,SASS_VFS_OK}, c = {"cc",2,0,0,SASS_VFS_OK};
  struct SassVfs* v = sass_vfs_create(5,2); struct SassVfsView *x = NULL, *y = NULL; bool exists = false;
  assert(v); assert(sass_vfs_register(v,"/v/a",&a,load,release)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/v/b",&b,load,release)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/v/c",&c,load,release)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/v/a",&a,load,release)==SASS_VFS_EXISTS);
  assert(sass_vfs_exists(v,"/v/other/../a",&exists)==SASS_VFS_OK && exists && a.loads==0);
  assert(sass_vfs_acquire(v,"/v/a",&x)==SASS_VFS_OK && a.releases==1);
  assert(sass_vfs_view_length(x)==3 && memcmp(sass_vfs_view_data(x),"a\0b",3)==0);
  assert(sass_vfs_discard(v,"/v/a")==SASS_VFS_PINNED);
  assert(sass_vfs_acquire(v,"/v/b",&y)==SASS_VFS_OK); sass_vfs_release(y);
  assert(sass_vfs_acquire(v,"/v/c",&y)==SASS_VFS_OK); sass_vfs_release(y);
  assert(sass_vfs_view_data(x)[2]=='b'); sass_vfs_release(x);
  assert(sass_vfs_acquire(v,"/v/b",&y)==SASS_VFS_OK && b.loads==2); sass_vfs_release(y);
  assert(sass_vfs_loaded_bytes(v)==4 && sass_vfs_loaded_files(v)==2);
  assert(sass_vfs_discard(v,"/v/b")==SASS_VFS_OK);
  assert(sass_vfs_loaded_files(v)==1); sass_vfs_delete(v);
}
static void limits_and_failure(void) {
  Source a = {"long",4,0,0,SASS_VFS_OK}, b = {"x",1,0,0,SASS_VFS_LOAD_FAILED};
  struct SassVfs* v = sass_vfs_create(3,1); struct SassVfsView* x = NULL;
  assert(sass_vfs_register(v,"/a",&a,load,release)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/b",&b,load,release)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/a",&x)==SASS_VFS_LIMIT && x==NULL && a.releases==1);
  assert(sass_vfs_acquire(v,"/b",&x)==SASS_VFS_LOAD_FAILED && x==NULL);
  assert(sass_vfs_acquire(v,"/missing",&x)==SASS_VFS_NOT_FOUND);
  sass_vfs_delete(v);
}
static void compile_virtual(void) {
  Source a={"@use 'module'; @import 'legacy'; a {v: module.$v}",49,0,0,SASS_VFS_OK};
  Source b={"$v: 42;",7,0,0,SASS_VFS_OK}; Source c={"b {x: 1}",8,0,0,SASS_VFS_OK};
  struct SassVfs* v = sass_vfs_create(64,1); struct SassCompiler* compiler = sass_make_compiler();
  struct SassImport* input; const char* output;
  a.length=strlen(a.data); b.length=strlen(b.data); c.length=strlen(c.data);
  assert(v && compiler); assert(sass_vfs_register(v,"/virtual/input.scss",&a,load,release)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/virtual/_module.scss",&b,load,release)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/virtual/_legacy.scss",&c,load,release)==SASS_VFS_OK);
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
  struct SassVfs* v=sass_vfs_create(2,2); struct SassVfsView *x=NULL,*y=NULL;
  assert(v && sass_vfs_register(v,"/a",&a,load,release)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/b",&b,load,release)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"/c",&c,load,release)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/a",&x)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"/b",&y)==SASS_VFS_OK);
  { struct SassVfsView* z=NULL; assert(sass_vfs_acquire(v,"/c",&z)==SASS_VFS_LIMIT && !z); }
  sass_vfs_release(x); sass_vfs_release(y);
  assert(sass_vfs_acquire(v,"/a",&x)==SASS_VFS_OK); sass_vfs_release(x);
  assert(sass_vfs_acquire(v,"/c",&x)==SASS_VFS_OK); sass_vfs_release(x);
  assert(sass_vfs_acquire(v,"/a",&x)==SASS_VFS_OK && a.loads==1); sass_vfs_release(x);
  assert(sass_vfs_acquire(v,"/b",&x)==SASS_VFS_OK && b.loads==2); sass_vfs_release(x);
  assert(c.loads==2 && c.releases==2); sass_vfs_delete(v);
}
static void direct_content_and_disk_isolation(void) {
  Source part={"$value: 7;",10,0,0,SASS_VFS_OK};
  struct SassVfs* v=sass_vfs_create(0,0); struct SassCompiler* c=sass_make_compiler();
  struct SassImport* in; char path[4096]; char *slash, *back;
  assert(v && c); assert(sass_vfs_register(v,"/virtual/_part.scss",&part,load,release)==SASS_VFS_OK);
  assert(sass_compiler_set_vfs(c,v)==SASS_VFS_OK);
  in=sass_make_content_import("@use 'part'; a {v: part.$value}","/virtual/input.scss");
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
  struct SassVfs* v=sass_vfs_create(3,0); struct SassCompiler* c=sass_make_compiler();
  struct SassImport* in=sass_make_file_import("/virtual/input.scss");
  assert(v && c && in); assert(sass_vfs_register(v,"/virtual/input.scss",&a,load,release)==SASS_VFS_OK);
  assert(sass_compiler_set_vfs(c,v)==SASS_VFS_OK); sass_compiler_set_suppress_stderr(c,true);
  sass_compiler_set_entry_point(c,in); sass_delete_import(in); sass_compiler_parse(c);
  assert(sass_compiler_get_status(c)!=0);
  assert(strstr(sass_error_get_formatted(sass_compiler_get_error(c)),"VFS cache limit exceeded"));
  assert(a.loads==1 && a.releases==1); sass_delete_compiler(c); sass_vfs_delete(v);
}
static void ADDCALL duplicate_warning(void* cookie, const char* path) {
  int* warnings = (int*)cookie;
  assert(strstr(path, "/base/file.scss")); ++*warnings;
}
static void registration_base_and_collisions(void) {
  Source a={"a { value: 1 }",14,0,0,SASS_VFS_OK}, b={"a { value: 2 }",14,0,0,SASS_VFS_OK};
  int warnings=0; bool exists=false; struct SassVfsView* view=NULL;
  struct SassVfs* v=sass_vfs_create_with_options(0,0,"/base",SASS_VFS_DUPLICATE_WARN,duplicate_warning,&warnings,false);
  struct SassCompiler* c; struct SassImport* in;
  assert(v && strstr(sass_vfs_base(v), "/base"));
  assert(sass_vfs_register(v,"file.scss",&a,load,release)==SASS_VFS_OK);
  assert(sass_vfs_exists(v,"./file.scss",&exists)==SASS_VFS_OK && exists);
  assert(sass_vfs_acquire(v,"file.scss",&view)==SASS_VFS_OK);
  assert(sass_vfs_register(v,"file.scss",&b,load,release)==SASS_VFS_PINNED && warnings==0);
  sass_vfs_release(view);
  assert(sass_vfs_register(v,"file.scss",&b,load,release)==SASS_VFS_OK && warnings==1);
  assert(sass_vfs_acquire(v,"file.scss",&view)==SASS_VFS_OK && sass_vfs_view_data(view)[11]=='2');
  sass_vfs_release(view);
  c=sass_make_compiler(); in=sass_make_file_import("file.scss");
  assert(c && in && sass_compiler_set_vfs(c,v)==SASS_VFS_OK);
  sass_compiler_set_entry_point(c,in); sass_delete_import(in); sass_compiler_set_suppress_stderr(c,true);
  sass_compiler_parse(c); sass_compiler_compile(c); sass_compiler_render(c);
  if (sass_compiler_get_status(c)) fprintf(stderr, "%s\n", sass_error_get_formatted(sass_compiler_get_error(c)));
  assert(sass_compiler_get_status(c)==0 && strstr(sass_compiler_get_output_string(c),"2"));
  sass_delete_compiler(c); sass_vfs_delete(v);
  assert(!sass_vfs_create_with_options(0,0,NULL,SASS_VFS_DUPLICATE_WARN,NULL,NULL,false));
}
static void disk_fallback(void) {
  char base[4096]; char *slash, *back;
  struct SassVfs *v, *limited; struct SassVfsView* view=NULL;
  struct SassCompiler* c; struct SassImport* in; bool exists=false;
  Source bad={"",0,0,0,SASS_VFS_LOAD_FAILED};
  assert(strlen(__FILE__) + 30 < sizeof(base)); strcpy(base,__FILE__);
  slash=strrchr(base,'/'); back=strrchr(base,'\\'); if (!slash || (back && back>slash)) slash=back;
  assert(slash); strcpy(slash+1,"spec-runner-fixtures/loose");
  v=sass_vfs_create_with_options(0,0,base,SASS_VFS_DUPLICATE_STRICT,NULL,NULL,true);
  assert(v && sass_vfs_exists(v,"input.scss",&exists)==SASS_VFS_OK && exists);
  assert(sass_vfs_acquire(v,"input.scss",&view)==SASS_VFS_OK);
  assert(sass_vfs_loaded_files(v)==1 && sass_vfs_loaded_bytes(v)==sass_vfs_view_length(view));
  assert(sass_vfs_register(v,"input.scss",&bad,load,release)==SASS_VFS_PINNED);
  sass_vfs_release(view);
  assert(sass_vfs_register(v,"input.scss",&bad,load,release)==SASS_VFS_OK);
  assert(sass_vfs_acquire(v,"input.scss",&view)==SASS_VFS_LOAD_FAILED && !view && bad.loads==1);
  sass_vfs_delete(v);
  v=sass_vfs_create_with_options(0,0,base,SASS_VFS_DUPLICATE_STRICT,NULL,NULL,true);
  c=sass_make_compiler(); in=sass_make_file_import("input.scss");
  assert(v && c && in && sass_compiler_set_vfs(c,v)==SASS_VFS_OK);
  sass_compiler_set_entry_point(c,in); sass_delete_import(in); sass_compiler_set_suppress_stderr(c,true);
  sass_compiler_parse(c); sass_compiler_compile(c); sass_compiler_render(c);
  assert(sass_compiler_get_status(c)==0 && sass_vfs_loaded_files(v)>=2);
  sass_delete_compiler(c); sass_vfs_delete(v);
  limited=sass_vfs_create_with_options(1,0,base,SASS_VFS_DUPLICATE_STRICT,NULL,NULL,true);
  assert(limited && sass_vfs_acquire(limited,"input.scss",&view)==SASS_VFS_LIMIT && !view);
  assert(sass_vfs_loaded_bytes(limited)==0); sass_vfs_delete(limited);
}
int main(void) { TEST_BEGIN(); TEST_RUN(cache_and_pins()); TEST_RUN(limits_and_failure()); TEST_RUN(compile_virtual()); TEST_RUN(pinned_limit_and_lru()); TEST_RUN(direct_content_and_disk_isolation()); TEST_RUN(compiler_reports_cache_failure()); TEST_RUN(registration_base_and_collisions()); TEST_RUN(disk_fallback()); return TEST_END(); }

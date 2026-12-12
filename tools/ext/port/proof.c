/* Extension proof (format 1): the Settings footer title gets " Ext 1" (the extension format) appended.
 * The text is formatted by the firmware's own snprintf (native 081890FA, 1.6.8), a real firmware call. */
#include "ext_api.h"
#define SNPRINTF NFN(0x081890fa,int(*)(char*,u32,const char*,...))
static const char fmt[]=" Ext %d";
static void title(char *text,u32 capacity){
 u32 n=0;while(n<capacity&&text[n])n++;
 if(n+8u<capacity)SNPRINTF(text+n,capacity-n,fmt,(int)EXT_FORMAT);
}
EXT_HEADER(0,(void*)title);

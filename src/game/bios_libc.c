#include "bios_libc.h"
#include <limits.h>
#include "ship_abort.h"
#include <string.h>

size_t ship_bios_strlen(const char *text)
{
    /* The guest may put NUL at the last backed byte. Use byte reads rather
     * than a host vectorized strlen that could fetch past the RAM mapping. */
    const volatile unsigned char *p=(const volatile unsigned char *)text;
    size_t length=0;
    while(p[length])++length;
    return length;
}

char *ship_bios_strcpy(char *destination,const char *source)
{
    /* A separate size walk keeps the identical-pointer case well-defined.
     * The guest bridge leaves other overlapping strcpy calls on retail. */
    memmove(destination,source,ship_bios_strlen(source)+1u);
    return destination;
}

char *ship_bios_strcat(char *destination,const char *source)
{
    size_t at=ship_bios_strlen(destination);
    memmove(destination+at,source,ship_bios_strlen(source)+1u);
    return destination;
}

void *ship_bios_memmove(void *destination,const void *source,size_t size)
{
    /* Retail 80166f20 returns its final destination cursor, not always the
     * initial pointer: forward copies advance d by n, backward copies leave
     * d unchanged. Preserve that observable $v0 ABI result, including the
     * zero-length case, while delegating the copy to a safe host memmove. */
    if(size)memmove(destination,source,size);
    return (uintptr_t)destination < (uintptr_t)source
        ? (void *)((uintptr_t)destination+size) : destination;
}

void *ship_bios_memset(void *destination,int value,size_t size)
{
    if(size)memset(destination,value,size);
    return destination;
}

int32_t ship_bios_strcmp(const char *left,const char *right)
{
    const unsigned char *a=(const unsigned char *)left,*b=(const unsigned char *)right;
    while(*a && *a==*b){++a;++b;}
    return (int32_t)*a-(int32_t)*b;
}

int32_t ship_bios_strncmp(const char *left,const char *right,size_t size)
{
    const unsigned char *a=(const unsigned char *)left,*b=(const unsigned char *)right;
    for(size_t i=0;i<size;++i){
        int32_t difference=(int32_t)a[i]-(int32_t)b[i];
        if(difference || !a[i])return difference;
    }
    return 0;
}

int32_t ship_bios_atoi(const char *text)
{
    const unsigned char *p=(const unsigned char *)text;
    while(*p==' ' || (*p>='\t' && *p<='\r'))++p;
    unsigned negative=*p=='-';
    if(*p=='+' || *p=='-')++p;
    uint32_t value=0;
    while(*p>='0' && *p<='9'){value=value*10u+*p-'0';++p;}
    return (int32_t)(negative?0u-value:value);
}

int32_t ship_bios_toupper(int32_t character)
{
    uint32_t byte=(uint32_t)character&255;
    if(byte>='a' && byte<='z')byte-='a'-'A';
    return (int32_t)byte;
}

int32_t ship_bios_rand(ShipBiosRandom *random)
{
    random->state=random->state*1103515245u+12345u;
    ++random->draws;
    return (int32_t)((random->state>>16)&0x7fff);
}

void *ship_bios_memcpy(void *destination,const void *source,size_t size)
{
    /* The retail BIOS memcpy intentionally has memmove semantics. Do not impose
     * host memcpy's restrict/nonoverlap precondition on reconstructed callers. */
    if(size)memmove(destination,source,size);
    return destination;
}

/* Format each conversion with the host's integer/string formatter, never the
 * guest's vararg layout or host long width. No temporary dynamic allocation. */
static int32_t Format(char *destination,FILE *output,const char *format,va_list arguments)
{
    size_t written=0;
    while(*format){
        if(*format!='%'){
            if(destination)destination[written]=*format;
            else if(fputc((unsigned char)*format,output)==EOF)abort();
            ++format;++written;continue;
        }
        char specification[64];size_t length=0;
        specification[length++] = *format++;
        while(*format && strchr("-+ #0",*format)){
            if(length+2>=sizeof specification)abort();
            specification[length++]=*format++;
        }
        int width=0,precision=0,stars=0;
        if(*format=='*'){width=va_arg(arguments,int);stars=1;specification[length++]=*format++;}
        else while(*format>='0' && *format<='9'){
            if(length+2>=sizeof specification)abort();
            specification[length++]=*format++;
        }
        if(length+5>=sizeof specification)abort();
        if(*format=='.'){
            specification[length++]=*format++;
            if(*format=='*'){precision=va_arg(arguments,int);stars|=2;specification[length++]=*format++;}
            else while(*format>='0' && *format<='9'){
                if(length+2>=sizeof specification)abort();
                specification[length++]=*format++;
            }
        }
        unsigned short_argument=0;
        while(*format=='l' || *format=='h'){
            if(*format=='h')short_argument=1;
            ++format;
        }
        char conversion=*format;
        if(!conversion || !strchr("diouxXcsp%",conversion))abort();
        specification[length++]=*format++;specification[length]=0;
        int count;
        /* Deliberately preserve argument types for the host formatter. */
#define EMIT(value) do { \
    if(destination){ \
        if(stars==3)count=sprintf(destination+written,specification,width,precision,(value)); \
        else if(stars==1)count=sprintf(destination+written,specification,width,(value)); \
        else if(stars==2)count=sprintf(destination+written,specification,precision,(value)); \
        else count=sprintf(destination+written,specification,(value)); \
    }else{ \
        if(stars==3)count=fprintf(output,specification,width,precision,(value)); \
        else if(stars==1)count=fprintf(output,specification,width,(value)); \
        else if(stars==2)count=fprintf(output,specification,precision,(value)); \
        else count=fprintf(output,specification,(value)); \
    } \
}while(0)
        switch(conversion){
        case 's':{const char *value=va_arg(arguments,const char *);EMIT(value);break;}
        case 'p':{void *value=va_arg(arguments,void *);EMIT(value);break;}
        case 'd':case 'i':{int32_t value=va_arg(arguments,int32_t);
            if(short_argument && destination)value=(int16_t)value;
            EMIT(value);break;}
        case 'c':{int value=va_arg(arguments,int)&255;EMIT(value);break;}
        case '%':
            if(stars)abort();
            if(destination)destination[written]='%';
            else if(fputc('%',output)==EOF)abort();
            count=1;break;
        default:{uint32_t value=va_arg(arguments,uint32_t);
            if(short_argument && destination)value=(uint16_t)value;
            EMIT(value);break;}
        }
#undef EMIT
        if(count<0 || written>(size_t)INT32_MAX-(unsigned)count)abort();
        written+=(unsigned)count;
    }
    if(destination)destination[written]=0;
    else if(fflush(output)==EOF)abort();
    return (int32_t)written;
}

int32_t ship_bios_vsprintf(char *destination,const char *format,va_list arguments)
{
    va_list copy;va_copy(copy,arguments);
    int32_t result=Format(destination,NULL,format,copy);
    va_end(copy);return result;
}

int32_t ship_bios_sprintf(char *destination,const char *format,...)
{
    va_list arguments;va_start(arguments,format);
    int32_t result=Format(destination,NULL,format,arguments);
    va_end(arguments);return result;
}

int32_t ship_bios_printf(FILE *output,const char *format,...)
{
    va_list arguments;va_start(arguments,format);
    Format(NULL,output,format,arguments);
    va_end(arguments);return 0;
}

int32_t ship_bios_puts(FILE *output,const char *text)
{
    if(fputs(text,output)==EOF || fflush(output)==EOF)abort();
    return 0; /* BIOS puts does not append a newline. */
}

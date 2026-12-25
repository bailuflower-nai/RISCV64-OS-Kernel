#include "kernel.h"

struct out_state{
    char *buf;
    size_t size;
    size_t pos;
};

static void emit(struct out_state *out,char c){
    if(out->pos+1<out->size){//size是无符号数，不-1保证无下溢
        out->buf[out->pos]=c;
    }
    out->pos++;
}

static void emits(struct out_state *out,char *s){
    while(*s){
        emit(out,*s++);
    }
}

static void emit_unsigned(struct out_state *out,uint64_t val,unsigned base,int up,int width,char pad,int ifleft){
    char tmp[64];
    const char *digit=up?"0123456789ABCDEFG":"0123456789abcdefg";
    int n=0;
    do{
        tmp[n++]=digit[val%base];
        val/=base;
    }while(val);
    if(!ifleft){
        while(n<width && n<(int)sizeof(tmp)){
            tmp[n++]=pad;
        }
        while(n>0){
            emit(out,tmp[--n]);//逆向保存
        }
    }
    else{
        pad=' ';
        int len=n;
        while(n>0){
            emit(out,tmp[--n]);//逆向保存
        }
        while(len<width && len<(int)sizeof(tmp)){
            emit(out,' ');
            len++;
        }
    }
}
static void emit_signed(struct out_state *out,int64_t val,int width,char pad,int ifleft){
    uint64_t uval=val<0?-(uint64_t)val:(uint64_t)val;//防止最小int的ub
    char tmp[32];
    int n=0;
    do{
        tmp[n++]=(char)('0'+uval%10);
        uval/=10;
    }while(uval);
    int len=n+(val<0);
    if(!ifleft){
        if(pad==' '){
            while(len<width){
                emit(out,' ');
                len++;
            }//和插入到tmp是等价的
        }
        if(val<0){
            emit(out,'-');
        }
        if(pad=='0'){
            while(len<width){
                emit(out,'0');
                len++;
            }
        }
        while(n>0){
            emit(out,tmp[--n]);
        }
    }
    else{
        pad=' ';
        if(val<0){
            emit(out,'-');
        }
        if(pad=='0'){
            while(len<width){
                emit(out,'0');
                len++;
            }
        }
        while(n>0){
            emit(out,tmp[--n]);
        }
        if(pad==' '){
            while(len<width){
                emit(out,' ');
                len++;
            }//和插入到tmp是等价的
        }
    }
}

int vsnprintf(char *buf,size_t size,const char *fmt,va_list ap){
    struct out_state out={.buf=buf,.size=size,.pos=0};

    while(*fmt){
        if(*fmt!='%'){
            emit(&out,*fmt++);
            continue;
        }
        fmt++;

        int ifleft=0;
        if(*fmt=='-'){
            ifleft=1;
            fmt++;
        }

        char pad=' ';
        if(*fmt=='0'){
            pad='0';
            fmt++;
        }

        int width=0;//width用于pad
        while(*fmt>='0' && *fmt<='9'){
            width=width*10+(*fmt-'0');
            fmt++;
        }

        int iflong=0;
        while(*fmt=='l' || *fmt=='z'){//因为有ll
            iflong=1;
            fmt++;
        }

        switch(*fmt){
            case 'd':
            case 'i':{
                int64_t val=iflong?va_arg(ap,long):va_arg(ap,int);
                emit_signed(&out,val,width,pad,ifleft);
                break;
            }
            case 'u':
            case 'X':
            case 'x':{
                uint64_t val=iflong?va_arg(ap,unsigned long):va_arg(ap,unsigned int);
                unsigned base=(*fmt=='u')?10:16;
                emit_unsigned(&out,val,base,*fmt=='X',width,pad,ifleft);
                break;
            }
            case 'p':{//指针
                uint64_t val=(uint64_t)va_arg(ap,void *);
                emits(&out,"0x");
                emit_unsigned(&out,val,16,0,16,'0',ifleft);
                break;
            }
            case 'b':{
                uint64_t val=iflong?va_arg(ap,unsigned long):va_arg(ap,unsigned int);
                emit_unsigned(&out,val,2,0,width,pad,ifleft);
                break;
            }
            case 'c':{
                emit(&out,(char)va_arg(ap,int));//默认实参提升
                break;
            }
            case 's':{
                const char *s=va_arg(ap,const char*);
                emits(&out,s?s:"NULL");
                break;
            }
            case '%':{
                emit(&out,'%');
                break;
            }
            case '\0':{
                goto done;
            }
            default:
            emit(&out,'%');
            emit(&out,*fmt);
            break;
        }
        fmt++;
    }
done:
    if(size>0){
        buf[out.pos<size?out.pos:size-1]='\0';
    }
    return (int)out.pos;
}

int snprintf(char *buf,size_t size,const char *fmt,...){
    va_list ap;
    va_start(ap,fmt);
    int n=vsnprintf(buf,size,fmt,ap);
    va_end(ap);
    return n;
}

int printf(const char *fmt,...){
    char buf[512];
    va_list ap;
    va_start(ap,fmt);
    int n=vsnprintf(buf,sizeof(buf),fmt,ap);
    va_end(ap);
    for(char *p=buf;*p;p++){
        putchar(*p);
    }
    return n;
}

void panic(const char *fmt,...){
    sbi_console_putchar('\n');
    char buf[512];
    va_list ap;
    va_start(ap,fmt);
    vsnprintf(buf,sizeof(buf),fmt,ap);
    va_end(ap);
    char *ch=buf;
    while(*ch){
        sbi_console_putchar(*ch);
        ch++;
    }
    sbi_shutdown();
}
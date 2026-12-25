#include "kernel.h"

void *memset(void *ptr,int c,size_t size){
    uint8_t *p=(uint8_t*)ptr;
    while(size--){
        *p=(uint8_t)c;
        p++;
    }
    return ptr;
}

void *memcpy(void *ptr,const void *s,size_t size){
    uint8_t *p=(uint8_t*)ptr;
    const uint8_t *tmp=(const uint8_t*)s;
    while(size--){
        *p++=*tmp++;
    }
    return ptr;
}

void *memmove(void *ptr,const void *s,size_t size){
    uint8_t *p=(uint8_t*)ptr;
    const uint8_t *tmp=(const uint8_t*)s;
    if(p<tmp){
        while(size--)*p++=*tmp++;
    }
    else{
        p+=size;
        tmp+=size;
        while(size--)*--p=*--tmp;
    }
    return ptr;
}

size_t strlen(const char *s){
    size_t size=0;
    while(s[size]){
        size++;
    }
    return size;
}

int strcmp(const char *a,const char *b){
    while(*a && *a==*b){
        a++;
        b++;
    }
    return (unsigned char)*a-(unsigned char)*b;
}

char *strcpy(char *ptr,const char *s){
    char *p=ptr;
    while(*s){
        *p++=*s++;
    }
    *p='\0';
    return ptr;
}

int memcmp(const void *s1,const void *s2,size_t n){
    const uint8_t *a=(const uint8_t *)s1;
    const uint8_t *b=(const uint8_t *)s2;
    while(n--){
        if(*a!=*b)return (int)*a-(int)*b;
        a++;
        b++;
    }
    return 0;
}

int strncmp(const char *a,const char *b,size_t n){
    while(n--){
        if(*a!=*b || *a=='\0')return (unsigned char)*a-(unsigned char)*b;
        a++;
        b++;
    }
    return 0;
}

char *strncpy(char *ptr,const char *s,size_t n){
    char *p=ptr;
    while(n && *s){
        *p++=*s++;
        n--;
    }
    while(n--){
        *p++='\0';
    }
    return ptr;
}
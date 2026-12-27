#include "md.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char *data; size_t len, cap; } Buf;
static void buf_init(Buf *b){ b->cap=1024; b->len=0; b->data=malloc(b->cap); b->data[0]='\0'; }
static void buf_append(Buf *b, const char *s, size_t n){
    while (b->len+n+1 > b->cap){ b->cap*=2; b->data=realloc(b->data,b->cap); }
    memcpy(b->data+b->len, s, n); b->len+=n; b->data[b->len]='\0';
}
static void buf_puts(Buf *b, const char *s){ buf_append(b,s,strlen(s)); }
static void buf_putc(Buf *b, char c){ buf_append(b,&c,1); }

static void render_inline(Buf *out, const char *s, size_t len){
    size_t i=0;
    while (i<len){
        if (i+1<len && s[i]=='*' && s[i+1]=='*'){
            size_t j=i+2; while (j+1<len && !(s[j]=='*'&&s[j+1]=='*')) j++;
            if (j+1<len){ buf_puts(out,"<strong>"); render_inline(out,s+i+2,j-(i+2)); buf_puts(out,"</strong>"); i=j+2; continue; }
        }
        if (s[i]=='*' && i+1<len && s[i+1]!='*'){
            size_t j=i+1; while (j<len && s[j]!='*') j++;
            if (j<len){ buf_puts(out,"<em>"); render_inline(out,s+i+1,j-(i+1)); buf_puts(out,"</em>"); i=j+1; continue; }
        }
        if (s[i]=='`'){
            size_t j=i+1; while (j<len && s[j]!='`') j++;
            if (j<len){ buf_puts(out,"<code>"); buf_append(out,s+i+1,j-(i+1)); buf_puts(out,"</code>"); i=j+1; continue; }
        }
        if (s[i]=='['){
            size_t c=i+1; while (c<len && s[c]!=']') c++;
            if (c<len && c+1<len && s[c+1]=='('){
                size_t e=c+2; while (e<len && s[e]!=')') e++;
                if (e<len){ buf_puts(out,"<a href=\""); buf_append(out,s+c+2,e-(c+2)); buf_puts(out,"\">"); render_inline(out,s+i+1,c-(i+1)); buf_puts(out,"</a>"); i=e+1; continue; }
            }
        }
        buf_putc(out,s[i]); i++;
    }
}

char *md_to_html(const char *src, size_t len){
    Buf out; buf_init(&out);
    size_t i=0;
    while (i<len){
        while (i<len && (src[i]=='\n'||src[i]=='\r')) i++;
        if (i>=len) break;
        size_t le=i; while (le<len && src[le]!='\n') le++;
        size_t ll=le-i;
        if (src[i]=='#'){
            size_t lv=0; while (i+lv<le && src[i+lv]=='#' && lv<6) lv++;
            if (i+lv<le && src[i+lv]==' '){
                char tag[16]; snprintf(tag,sizeof(tag),"<h%zu>",lv); buf_puts(&out,tag);
                render_inline(&out,src+i+lv+1,ll-lv-1);
                snprintf(tag,sizeof(tag),"</h%zu>\n",lv); buf_puts(&out,tag);
                i=le+1; continue;
            }
        }
        if (ll>=2 && src[i]=='-' && src[i+1]==' '){
            buf_puts(&out,"<ul>\n");
            while (i<len && src[i]=='-' && i+1<len && src[i+1]==' '){
                buf_puts(&out,"<li>");
                size_t ie=i; while (ie<len && src[ie]!='\n') ie++;
                render_inline(&out,src+i+2,ie-(i+2));
                buf_puts(&out,"</li>\n"); i=ie+1;
            }
            buf_puts(&out,"</ul>\n"); continue;
        }
        size_t pe=i;
        while (pe<len){ if (src[pe]=='\n' && (pe+1>=len||src[pe+1]=='\n')) break; pe++; }
        buf_puts(&out,"<p>"); render_inline(&out,src+i,pe-i); buf_puts(&out,"</p>\n");
        i=pe+1;
    }
    return out.data;
}
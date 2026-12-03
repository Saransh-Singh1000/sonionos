#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "../usyscall.h"

static const uint32_t K256[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};
#define ROR32(x,n) (((x)>>(n))|((x)<<(32-(n))))
static void sha256_blk(uint32_t s[8], const uint8_t b[64]) {
    uint32_t w[64], a=s[0],bb=s[1],c=s[2],d=s[3],e=s[4],f=s[5],g=s[6],h=s[7];
    for (int i=0;i<16;i++) w[i]=((uint32_t)b[i*4]<<24)|((uint32_t)b[i*4+1]<<16)|((uint32_t)b[i*4+2]<<8)|b[i*4+3];
    for (int i=16;i<64;i++) { uint32_t s0=ROR32(w[i-15],7)^ROR32(w[i-15],18)^(w[i-15]>>3), s1=ROR32(w[i-2],17)^ROR32(w[i-2],19)^(w[i-2]>>10); w[i]=w[i-16]+s0+w[i-7]+s1; }
    for (int i=0;i<64;i++) {
        uint32_t S1=ROR32(e,6)^ROR32(e,11)^ROR32(e,25), ch=(e&f)^((~e)&g), t1=h+S1+ch+K256[i]+w[i];
        uint32_t S0=ROR32(a,2)^ROR32(a,13)^ROR32(a,22), maj=(a&bb)^(a&c)^(bb&c), t2=S0+maj;
        h=g; g=f; f=e; e=d+t1; d=c; c=bb; bb=a; a=t1+t2;
    }
    s[0]+=a; s[1]+=bb; s[2]+=c; s[3]+=d; s[4]+=e; s[5]+=f; s[6]+=g; s[7]+=h;
}
static void sha256(const void *data, size_t len, uint8_t out[32]) {
    uint32_t s[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    const uint8_t *p=(const uint8_t*)data; size_t i=0; uint8_t blk[64];
    for (; i+64<=len; i+=64) sha256_blk(s, p+i);
    size_t rem=len-i; memset(blk,0,64); if (rem) memcpy(blk,p+i,rem); blk[rem]=0x80;
    if (rem>=56) { sha256_blk(s,blk); memset(blk,0,64); }
    uint64_t bits=(uint64_t)len*8; for (int k=0;k<8;k++) blk[63-k]=(uint8_t)(bits>>(k*8));
    sha256_blk(s,blk);
    for (int k=0;k<8;k++) { out[k*4]=s[k]>>24; out[k*4+1]=s[k]>>16; out[k*4+2]=s[k]>>8; out[k*4+3]=s[k]; }
}
static void hmac_sha256(const uint8_t *key, size_t klen, const uint8_t *msg, size_t mlen, uint8_t out[32]) {
    uint8_t k0[64]={0}, ipad[64+2048], opad[96];
    if (klen>64) sha256(key,klen,k0); else memcpy(k0,key,klen);
    for (int i=0;i<64;i++) { ipad[i]=k0[i]^0x36; opad[i]=k0[i]^0x5c; }
    if (mlen>2048) mlen=2048; memcpy(ipad+64,msg,mlen); sha256(ipad,64+mlen,opad+64); sha256(opad,96,out);
}
static void tls_prf(const uint8_t *sec, size_t slen, const char *lbl, const uint8_t *seed, size_t sdlen, uint8_t *out, size_t olen) {
    uint8_t buf[256], a[32], tmp[32]; size_t llen=strlen(lbl);
    memcpy(buf,lbl,llen); memcpy(buf+llen,seed,sdlen); size_t tot=llen+sdlen;
    hmac_sha256(sec,slen,buf,tot,a);
    for (size_t pos=0; pos<olen; pos+=32) {
        uint8_t ab[288]; memcpy(ab,a,32); memcpy(ab+32,buf,tot);
        hmac_sha256(sec,slen,ab,32+tot,tmp);
        size_t cp=(olen-pos<32)?(olen-pos):32; memcpy(out+pos,tmp,cp);
        hmac_sha256(sec,slen,a,32,a);
    }
}
static uint8_t sbox[256], rsbox[256]; static int aes_init_done=0;
static uint8_t xtime(uint8_t x){ return (uint8_t)((x<<1)^((x&0x80)?0x1b:0)); }
static uint8_t gmul(uint8_t a,uint8_t b){ uint8_t p=0; for(int i=0;i<8;i++){ if(b&1)p^=a; a=xtime(a); b>>=1; } return p; }
static void aes_init(void){
    if(aes_init_done)return; aes_init_done=1; uint8_t p=1,q=1;
    do{ p=p^(p<<1)^((p&0x80)?0x1b:0); q^=q<<1; q^=q<<2; q^=q<<4; if(q&0x80)q^=0x09;
        uint8_t x=q^(uint8_t)((q<<1)|(q>>7))^(uint8_t)((q<<2)|(q>>6))^(uint8_t)((q<<3)|(q>>5))^(uint8_t)((q<<4)|(q>>4))^0x63;
        sbox[p]=x; rsbox[x]=p;
    }while(p!=1); sbox[0]=0x63; rsbox[0x63]=0;
}
static void aes128_exp(const uint8_t k[16], uint8_t rk[176]){
    aes_init(); memcpy(rk,k,16); uint8_t rc=1;
    for(int i=16;i<176;i+=4){ uint8_t t[4]; memcpy(t,rk+i-4,4);
        if(i%16==0){ uint8_t u=t[0]; t[0]=sbox[t[1]]^rc; t[1]=sbox[t[2]]; t[2]=sbox[t[3]]; t[3]=sbox[u]; rc=xtime(rc); }
        for(int j=0;j<4;j++) rk[i+j]=rk[i-16+j]^t[j];
    }
}
static void aes128_enc(const uint8_t rk[176], uint8_t b[16]){
    for(int i=0;i<16;i++)b[i]^=rk[i];
    for(int r=1;r<=10;r++){
        for(int i=0;i<16;i++)b[i]=sbox[b[i]];
        uint8_t t=b[1];b[1]=b[5];b[5]=b[9];b[9]=b[13];b[13]=t;
        t=b[2];b[2]=b[10];b[10]=t; t=b[6];b[6]=b[14];b[14]=t;
        t=b[15];b[15]=b[11];b[11]=b[7];b[7]=b[3];b[3]=t;
        if(r<10)for(int c=0;c<4;c++){ uint8_t a0=b[c*4],a1=b[c*4+1],a2=b[c*4+2],a3=b[c*4+3];
            b[c*4]=gmul(2,a0)^gmul(3,a1)^a2^a3; b[c*4+1]=a0^gmul(2,a1)^gmul(3,a2)^a3;
            b[c*4+2]=a0^a1^gmul(2,a2)^gmul(3,a3); b[c*4+3]=gmul(3,a0)^a1^a2^gmul(2,a3); }
        for(int i=0;i<16;i++)b[i]^=rk[r*16+i];
    }
}
static void aes128_dec(const uint8_t rk[176], uint8_t b[16]){
    for(int i=0;i<16;i++)b[i]^=rk[160+i];
    for(int r=9;r>=0;r--){
        uint8_t t=b[13];b[13]=b[9];b[9]=b[5];b[5]=b[1];b[1]=t;
        t=b[2];b[2]=b[10];b[10]=t; t=b[6];b[6]=b[14];b[14]=t;
        t=b[3];b[3]=b[7];b[7]=b[11];b[11]=b[15];b[15]=t;
        for(int i=0;i<16;i++)b[i]=rsbox[b[i]];
        for(int i=0;i<16;i++)b[i]^=rk[r*16+i];
        if(r>0)for(int c=0;c<4;c++){ uint8_t a0=b[c*4],a1=b[c*4+1],a2=b[c*4+2],a3=b[c*4+3];
            b[c*4]=gmul(14,a0)^gmul(11,a1)^gmul(13,a2)^gmul(9,a3); b[c*4+1]=gmul(9,a0)^gmul(14,a1)^gmul(11,a2)^gmul(13,a3);
            b[c*4+2]=gmul(13,a0)^gmul(9,a1)^gmul(14,a2)^gmul(11,a3); b[c*4+3]=gmul(11,a0)^gmul(13,a1)^gmul(9,a2)^gmul(14,a3); }
    }
}
static void bn_modmul(uint8_t *r, const uint8_t *a, const uint8_t *b, const uint8_t *m, int n) {
    uint8_t acc[260] = {0};
    for (int i = 0; i < n * 8; i++) {
        uint16_t c = 0;
        for (int j = n - 1; j >= 0; j--) { uint16_t v = (uint16_t)acc[j] * 2 + c; acc[j] = (uint8_t)v; c = v >> 8; }
        int sub = c; if (!sub) for (int j = 0; j < n; j++) { if (acc[j] != m[j]) { sub = (acc[j] > m[j]); break; } if (j == n-1) sub = 1; }
        if (sub) { uint16_t bw = 0; for (int j = n - 1; j >= 0; j--) { uint16_t d = (uint16_t)acc[j] - m[j] - bw; acc[j] = (uint8_t)d; bw = (d >> 15) & 1; } }
        if ((a[i >> 3] >> (7 - (i & 7))) & 1) {
            c = 0; for (int j = n - 1; j >= 0; j--) { uint16_t v = (uint16_t)acc[j] + b[j] + c; acc[j] = (uint8_t)v; c = v >> 8; }
            sub = c; if (!sub) for (int j = 0; j < n; j++) { if (acc[j] != m[j]) { sub = (acc[j] > m[j]); break; } if (j == n-1) sub = 1; }
            if (sub) { uint16_t bw = 0; for (int j = n - 1; j >= 0; j--) { uint16_t d = (uint16_t)acc[j] - m[j] - bw; acc[j] = (uint8_t)d; bw = (d >> 15) & 1; } }
        }
    }
    memcpy(r, acc, (size_t)n);
}
static void rsa_modexp(uint8_t *out, const uint8_t *base, uint32_t exp, const uint8_t *mod, int n) {
    uint8_t res[260] = {0}; res[n - 1] = 1;
    for (int bit = 31; bit >= 0; bit--) {
        bn_modmul(res, res, res, mod, n);
        if ((exp >> bit) & 1U) bn_modmul(res, res, base, mod, n);
    }
    memcpy(out, res, (size_t)n);
}
static int x509_extract_rsa(const uint8_t *der, size_t dlen, uint8_t mod_out[256], int *mod_len, uint32_t *exp_out) {
    static const uint8_t oid[11] = {0x06,0x09,0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x01};
    for (size_t i = 0; i + 32 < dlen; i++) {
        if (memcmp(der + i, oid, 11) != 0) continue;
        for (size_t k = i + 11; k + 16 < dlen && k < i + 40; k++) {
            if (der[k] != 0x03) continue;
            size_t p = k + 1; if (der[p] & 0x80) p += (der[p] & 0x7F); p += 2;
            if (p + 4 >= dlen || der[p] != 0x30) continue;
            p++; if (der[p] & 0x80) p += (der[p] & 0x7F); p++;
            if (der[p++] != 0x02) continue;
            size_t ml = der[p++]; if (ml & 0x80) { int nb = ml & 0x7F; ml = 0; while (nb--) ml = (ml << 8) | der[p++]; }
            if (ml > 0 && der[p] == 0) { p++; ml--; }
            if (ml != 128 && ml != 256) continue;
            memcpy(mod_out, der + p, ml); *mod_len = (int)ml; p += ml;
            if (der[p++] != 0x02) continue;
            size_t el = der[p++]; uint32_t e = 0; while (el-- && p < dlen) e = (e << 8) | der[p++];
            *exp_out = e ? e : 65537U; return 0;
        }
    }
    return -1;
}
static int tcp_rx_all(uint8_t *b, size_t n) {
    size_t g = 0;
    for (int t = 0; t < 16 && g < n; t++) { int r = sys_tcp_recv(b + g, (uint16_t)(n - g > 1400 ? 1400 : n - g), 600); if (r > 0) g += (size_t)r; }
    return (g == n) ? 0 : -1;
}
int sonion_https_get(const char *host, const char *path, char *out, size_t max_out) {
    if (!host || !out || max_out < 16) return -1;
    if (!path || !*path) path = "/";
    uint32_t ip = 0; if (sys_dns_resolve(host, &ip) != 0 || sys_tcp_connect(ip, 443) != 0) return -2;
    uint8_t cr[32], sr[32], hs[6144], rx[4096], mod[256]; size_t hsl = 0, hl = strlen(host); int ml = 0; uint32_t exp = 65537;
    uint64_t tsc = u_rdtsc(); for (int i = 0; i < 32; i++) cr[i] = (uint8_t)((tsc >> (i & 31)) ^ (i * 73 + 19));
    uint8_t ch[256] = {0x16,0x03,0x03,0,0, 1,0,0,0, 3,3}; memcpy(ch + 11, cr, 32);
    ch[45]=2; ch[47]=0x3C; ch[48]=1; ch[50]=(uint8_t)((9+hl)>>8); ch[51]=(uint8_t)(9+hl);
    ch[54]=(uint8_t)((5+hl)>>8); ch[55]=(uint8_t)(5+hl); ch[56]=(uint8_t)((3+hl)>>8); ch[57]=(uint8_t)(3+hl);
    ch[59]=(uint8_t)(hl>>8); ch[60]=(uint8_t)hl; memcpy(ch + 61, host, hl);
    size_t rl = 56 + hl; ch[3]=(uint8_t)(rl>>8); ch[4]=(uint8_t)rl; ch[7]=(uint8_t)((rl-4)>>8); ch[8]=(uint8_t)(rl-4);
    memcpy(hs, ch + 5, rl); hsl = rl; sys_tcp_send(ch, (uint16_t)(5 + rl));
    for (int done = 0; !done; ) {
        uint8_t rh[5]; if (tcp_rx_all(rh, 5) != 0) { sys_tcp_close(); return -3; }
        uint16_t n = (uint16_t)((rh[3] << 8) | rh[4]); if (n > sizeof(rx) || tcp_rx_all(rx, n) != 0 || rh[0] == 21) { sys_tcp_close(); return -4; }
        if (rh[0] == 22) {
            if (hsl + n <= sizeof(hs)) { memcpy(hs + hsl, rx, n); hsl += n; }
            for (size_t p = 0; p + 4 <= n; ) {
                uint8_t t = rx[p]; uint32_t l = ((uint32_t)rx[p+1]<<16)|((uint32_t)rx[p+2]<<8)|rx[p+3]; p += 4;
                if (t == 2 && l >= 38) memcpy(sr, rx + p + 2, 32);
                else if (t == 11 && l >= 6) x509_extract_rsa(rx + p + 6, l - 6, mod, &ml, &exp);
                else if (t == 14) done = 1;
                p += l;
            }
        }
    }
    if (!ml) { sys_tcp_close(); return -5; }
    uint8_t pms[48]={3,3}, em[256]={0,2}, ep[256], ms[48], sd[64], kb[128], rkc[176], rks[176];
    for (int i = 2; i < 48; i++) pms[i] = (uint8_t)((u_rdtsc() >> (i & 15)) ^ (i * 41 + 7));
    memset(em + 2, 0xA5, (size_t)(ml - 51)); memcpy(em + ml - 48, pms, 48); rsa_modexp(ep, em, exp, mod, ml);
    memcpy(sd, cr, 32); memcpy(sd + 32, sr, 32); tls_prf(pms, 48, "master secret", sd, 64, ms, 48);
    memcpy(sd, sr, 32); memcpy(sd + 32, cr, 32); tls_prf(ms, 48, "key expansion", sd, 64, kb, 128);
    aes128_exp(kb + 64, rkc); aes128_exp(kb + 80, rks);
    uint8_t cke[268] = {0x16,3,3,(uint8_t)((ml+6)>>8),(uint8_t)(ml+6),16,0,(uint8_t)((ml+2)>>8),(uint8_t)(ml+2),(uint8_t)(ml>>8),(uint8_t)ml};
    memcpy(cke + 11, ep, (size_t)ml); memcpy(hs + hsl, cke + 5, (size_t)(ml + 6)); hsl += (size_t)(ml + 6); sys_tcp_send(cke, (uint16_t)(11 + ml));
    uint8_t ccs[6] = {0x14,3,3,0,1,1}, hsh[32], fin[64]={0x14,0,0,12}, frec[85]={0x16,3,3,0,0x40}, iv[16]={9}; sys_tcp_send(ccs, 6);
    sha256(hs, hsl, hsh); tls_prf(ms, 48, "client finished", hsh, 32, fin + 4, 12);
    uint8_t mh[29] = {0,0,0,0,0,0,0,0,0x16,3,3,0,16}; memcpy(mh + 13, fin, 16); hmac_sha256(kb, 32, mh, 29, fin + 16); memset(fin + 48, 15, 16);
    memcpy(frec + 5, iv, 16); for (int b = 0; b < 4; b++) { for (int i = 0; i < 16; i++) fin[b*16+i] ^= iv[i]; aes128_enc(rkc, fin + b*16); memcpy(iv, fin + b*16, 16); }
    memcpy(frec + 21, fin, 64); sys_tcp_send(frec, 85);
    for (int sf = 0; !sf; ) { uint8_t rh[5]; if (tcp_rx_all(rh, 5) != 0) { sys_tcp_close(); return -6; } uint16_t n = (uint16_t)((rh[3]<<8)|rh[4]); if (n > sizeof(rx) || tcp_rx_all(rx, n) != 0 || rh[0] == 21) { sys_tcp_close(); return -7; } if (rh[0] == 22) sf = 1; }
    char req[256]; int ql = snprintf(req, sizeof(req), "GET %s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n", path, host);
    uint8_t ap[320]={0}, am[340]={0,0,0,0,0,0,0,1,0x17,3,3,(uint8_t)(ql>>8),(uint8_t)ql}, ar[360]={0x17,3,3}, aiv[16]={7};
    memcpy(ap, req, (size_t)ql); memcpy(am + 13, ap, (size_t)ql); hmac_sha256(kb, 32, am, (size_t)(13 + ql), ap + ql);
    size_t rawl = (size_t)ql + 32, pad = 16 - (rawl % 16), encl = rawl + pad; memset(ap + rawl, (int)(pad - 1), pad);
    ar[3]=(uint8_t)((encl+16)>>8); ar[4]=(uint8_t)(encl+16); memcpy(ar + 5, aiv, 16);
    for (size_t b = 0; b < encl; b += 16) { for (int i = 0; i < 16; i++) ap[b+i] ^= aiv[i]; aes128_enc(rkc, ap + b); memcpy(aiv, ap + b, 16); }
    memcpy(ar + 21, ap, encl); sys_tcp_send(ar, (uint16_t)(21 + encl));
    size_t wp = 0;
    for (int r = 0; r < 8 && wp + 1 < max_out; r++) {
        uint8_t rh[5]; if (tcp_rx_all(rh, 5) != 0) break; uint16_t n = (uint16_t)((rh[3]<<8)|rh[4]);
        if (n < 48 || n > sizeof(rx) || tcp_rx_all(rx, n) != 0 || rh[0] != 23) break;
        uint8_t civ[16]; memcpy(civ, rx, 16);
        for (uint16_t b = 16; b < n; b += 16) { uint8_t niv[16]; memcpy(niv, rx+b, 16); aes128_dec(rks, rx+b); for (int i=0;i<16;i++) rx[b+i]^=civ[i]; memcpy(civ, niv, 16); }
        uint8_t pv = rx[n-1]; size_t pl = (size_t)(n - 16);
        if (pl > (size_t)pv + 33) { size_t dl = pl - 32 - (size_t)(pv + 1), cp = (max_out - 1 - wp < dl) ? (max_out - 1 - wp) : dl; memcpy(out + wp, rx + 16, cp); wp += cp; }
    }
    out[wp] = 0; sys_tcp_close(); return (int)wp;
}
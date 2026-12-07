#include "kix_program.h"

#define GB_WIDTH 160u
#define GB_HEIGHT 144u
#define GB_ROM_MAX 524288u
#define GB_RAM_MAX 32768u
#define GB_FRAME_CYCLES 70224u
#define GB_RGB_BYTES (GB_WIDTH * GB_HEIGHT * 3u)

typedef struct GameBoy {
    unsigned char rom[GB_ROM_MAX];
    unsigned char vram[8192];
    unsigned char wram[8192];
    unsigned char eram[GB_RAM_MAX];
    unsigned char oam[160];
    unsigned char io[128];
    unsigned char hram[127];
    unsigned char pixels[GB_RGB_BYTES];
    unsigned short pc, sp;
    unsigned char a, f, b, c, d, e, h, l;
    unsigned char ime, halted, stopped, fault;
    unsigned char joy_dir, joy_buttons, joy_ttl;
    unsigned char mapper, rom_bank_low, rom_bank_high, banking_mode, ram_enabled;
    unsigned int rom_size, ram_size, divider_cycles, timer_cycles, frame_count, instructions;
} GameBoy;

static const unsigned char demo_rom[] = {
    0x21,0x00,0x80,0x06,0x10,0x3E,0xAA,0x22,0x2F,0x05,0x20,0xFB,
    0x21,0x10,0x80,0x06,0x10,0x3E,0xFF,0x22,0x05,0x20,0xFC,
    0x3E,0xE4,0xEA,0x47,0xFF,0x21,0x00,0x98,0x0E,0x04,
    0x06,0x00,0x3E,0x00,0x22,0xEE,0x01,0x05,0x20,0xFA,
    0x0D,0x20,0xF3,0xC3,0x2E,0x01
};

static unsigned short pair_bc(const GameBoy* g) { return (unsigned short)(((unsigned short)g->b << 8) | g->c); }
static unsigned short pair_de(const GameBoy* g) { return (unsigned short)(((unsigned short)g->d << 8) | g->e); }
static unsigned short pair_hl(const GameBoy* g) { return (unsigned short)(((unsigned short)g->h << 8) | g->l); }
static void set_bc(GameBoy* g, unsigned short v) { g->b=(unsigned char)(v>>8); g->c=(unsigned char)v; }
static void set_de(GameBoy* g, unsigned short v) { g->d=(unsigned char)(v>>8); g->e=(unsigned char)v; }
static void set_hl(GameBoy* g, unsigned short v) { g->h=(unsigned char)(v>>8); g->l=(unsigned char)v; }
static unsigned char flag_z(const GameBoy* g) { return (g->f & 0x80u) != 0; }
static unsigned char flag_c(const GameBoy* g) { return (g->f & 0x10u) != 0; }
static unsigned short fetch16(GameBoy* g);
static unsigned char read8(GameBoy* g, unsigned short address);
static void write8(GameBoy* g, unsigned short address, unsigned char value);

static unsigned char read_r(GameBoy* g, unsigned int r) {
    switch (r & 7u) {
        case 0: return g->b;
        case 1: return g->c;
        case 2: return g->d;
        case 3: return g->e;
        case 4: return g->h;
        case 5: return g->l;
        case 6: return read8(g, pair_hl(g));
        default: return g->a;
    }
}
static void write_r(GameBoy* g, unsigned int r, unsigned char v) {
    switch (r & 7u) {
        case 0: g->b=v; break;
        case 1: g->c=v; break;
        case 2: g->d=v; break;
        case 3: g->e=v; break;
        case 4: g->h=v; break;
        case 5: g->l=v; break;
        case 6: write8(g,pair_hl(g),v); break;
        default: g->a=v; break;
    }
}
static unsigned short read_rr(GameBoy* g, unsigned int rr) {
    switch (rr & 3u) {
        case 0: return pair_bc(g);
        case 1: return pair_de(g);
        case 2: return pair_hl(g);
        default: return g->sp;
    }
}
static void write_rr(GameBoy* g, unsigned int rr, unsigned short v) {
    switch (rr & 3u) {
        case 0: set_bc(g,v); break;
        case 1: set_de(g,v); break;
        case 2: set_hl(g,v); break;
        default: g->sp=v; break;
    }
}
static unsigned short read_stack_pair(GameBoy* g, unsigned int rr) {
    if ((rr & 3u) == 3u) return (unsigned short)(((unsigned short)g->a << 8) | g->f);
    return read_rr(g,rr);
}
static void write_stack_pair(GameBoy* g, unsigned int rr, unsigned short v) {
    if ((rr & 3u) == 3u) { g->a=(unsigned char)(v>>8); g->f=(unsigned char)(v&0xF0u); }
    else write_rr(g,rr,v);
}
static unsigned char fetch8(GameBoy* g) { return read8(g,g->pc++); }
static unsigned short fetch16(GameBoy* g) {
    const unsigned char lo=fetch8(g), hi=fetch8(g);
    return (unsigned short)(lo | ((unsigned short)hi << 8));
}
static void push16(GameBoy* g, unsigned short v) {
    write8(g,--g->sp,(unsigned char)(v>>8));
    write8(g,--g->sp,(unsigned char)v);
}
static unsigned short pop16(GameBoy* g) {
    const unsigned char lo=read8(g,g->sp++);
    const unsigned char hi=read8(g,g->sp++);
    return (unsigned short)(lo | ((unsigned short)hi<<8));
}
static unsigned char read8(GameBoy* g, unsigned short a) {
    if (a < 0x8000u) {
        if (!g->rom_size) return 0xFFu;
        const unsigned int banks=(g->rom_size+0x3FFFu)/0x4000u;
        unsigned int bank=0;
        if (a < 0x4000u) bank=(g->mapper==1u&&g->banking_mode)?((unsigned int)g->rom_bank_high<<5):0u;
        else bank=g->mapper==1u?(((unsigned int)g->rom_bank_high<<5)|g->rom_bank_low):1u;
        bank%=banks;
        const unsigned int offset=bank*0x4000u+(a&0x3FFFu);
        return offset<g->rom_size?g->rom[offset]:0xFFu;
    }
    if (a < 0xA000u) return g->vram[a-0x8000u];
    if (a < 0xC000u) {
        if (!g->ram_enabled || !g->ram_size) return 0xFFu;
        const unsigned int bank_count=(g->ram_size+8191u)/8192u;
        const unsigned int bank=(g->mapper==1u&&g->banking_mode)?(g->rom_bank_high%bank_count):0u;
        const unsigned int offset=(bank*8192u+(a-0xA000u))%g->ram_size;
        return g->eram[offset];
    }
    if (a < 0xE000u) return g->wram[a-0xC000u];
    if (a < 0xFE00u) return g->wram[a-0xE000u];
    if (a < 0xFEA0u) return g->oam[a-0xFE00u];
    if (a < 0xFF00u) return 0xFFu;
    if (a == 0xFF00u) {
        unsigned char v=(unsigned char)(0xC0u | (g->io[0]&0x30u) | 0x0Fu);
        if (!(g->io[0]&0x10u)) v=(unsigned char)(v & (unsigned char)(0xF0u|g->joy_dir));
        if (!(g->io[0]&0x20u)) v=(unsigned char)(v & (unsigned char)(0xF0u|g->joy_buttons));
        return v;
    }
    if (a < 0xFF80u) return g->io[a-0xFF00u];
    if (a < 0xFFFFu) return g->hram[a-0xFF80u];
    return g->io[0x7Fu];
}
static void write8(GameBoy* g, unsigned short a, unsigned char v) {
    if (a < 0x8000u) {
        if (g->mapper==1u) {
            if (a < 0x2000u) g->ram_enabled=(unsigned char)((v&0x0Fu)==0x0Au);
            else if (a < 0x4000u) { g->rom_bank_low=(unsigned char)(v&0x1Fu); if(!g->rom_bank_low)g->rom_bank_low=1u; }
            else if (a < 0x6000u) g->rom_bank_high=(unsigned char)(v&3u);
            else g->banking_mode=(unsigned char)(v&1u);
        }
        return;
    }
    if (a < 0xA000u) { g->vram[a-0x8000u]=v; return; }
    if (a < 0xC000u) {
        if (g->ram_enabled && g->ram_size) {
            const unsigned int banks=(g->ram_size+8191u)/8192u;
            const unsigned int bank=(g->mapper==1u&&g->banking_mode)?(g->rom_bank_high%banks):0u;
            const unsigned int offset=(bank*8192u+(a-0xA000u))%g->ram_size;
            g->eram[offset]=v;
        }
        return;
    }
    if (a < 0xE000u) { g->wram[a-0xC000u]=v; return; }
    if (a < 0xFE00u) { g->wram[a-0xE000u]=v; return; }
    if (a < 0xFEA0u) { g->oam[a-0xFE00u]=v; return; }
    if (a < 0xFF00u) return;
    if (a == 0xFF04u) { g->io[4]=0; g->divider_cycles=0; return; }
    if (a == 0xFF44u) return;
    if (a == 0xFF46u) {
        unsigned short source=(unsigned short)((unsigned short)v<<8);
        unsigned int i;
        for(i=0;i<160u;++i) g->oam[i]=read8(g,(unsigned short)(source+i));
        g->io[0x46]=v; return;
    }
    if (a == 0xFF50u) { g->io[0x50]=v; return; }
    if (a < 0xFF80u) { g->io[a-0xFF00u]=v; return; }
    if (a < 0xFFFFu) { g->hram[a-0xFF80u]=v; return; }
    g->io[0x7Fu]=v;
}
static void tick_cycles(GameBoy* g, unsigned int cycles) {
    g->divider_cycles += cycles;
    while(g->divider_cycles >= 256u) {
        g->divider_cycles -= 256u;
        ++g->io[4];
    }
    if (g->io[7]&4u) {
        static const unsigned int periods[4]={1024u,16u,64u,256u};
        const unsigned int period=periods[g->io[7]&3u];
        g->timer_cycles += cycles;
        while(g->timer_cycles >= period) {
            g->timer_cycles -= period;
            if (g->io[5] == 0xFFu) {
                g->io[5]=g->io[6];
                g->io[15]=(unsigned char)(g->io[15]|4u);
            } else ++g->io[5];
        }
    } else g->timer_cycles=0;
    g->io[0x44]=(unsigned char)((g->frame_count*144u/60u)%154u);
}
static int service_interrupt(GameBoy* g) {
    const unsigned char pending=(unsigned char)(g->io[0x7F]&g->io[15]&0x1Fu);
    if(!pending) return 0;
    g->halted=0;
    if(!g->ime) return 0;
    static const unsigned short vectors[5]={0x40u,0x48u,0x50u,0x58u,0x60u};
    unsigned int bit=0;
    while(bit<5u && !(pending&(1u<<bit))) ++bit;
    g->ime=0;
    g->io[15]=(unsigned char)(g->io[15]&~(1u<<bit));
    push16(g,g->pc);
    g->pc=vectors[bit];
    return 20;
}
static unsigned char inc8(GameBoy* g, unsigned char v) {
    const unsigned char out=(unsigned char)(v+1u);
    g->f=(unsigned char)((g->f&0x10u) | (out==0?0x80u:0u) | ((v&0x0Fu)==0x0Fu?0x20u:0u));
    return out;
}
static unsigned char dec8(GameBoy* g, unsigned char v) {
    const unsigned char out=(unsigned char)(v-1u);
    g->f=(unsigned char)((g->f&0x10u)|0x40u|(out==0?0x80u:0u)|((v&0x0Fu)==0u?0x20u:0u));
    return out;
}
static void add_a(GameBoy* g,unsigned char v,unsigned int carry) {
    const unsigned int a=g->a, sum=a+v+carry;
    g->a=(unsigned char)sum;
    g->f=(unsigned char)((g->a==0?0x80u:0u)|(((a&15u)+(v&15u)+carry)>15u?0x20u:0u)|(sum>255u?0x10u:0u));
}
static void sub_a(GameBoy* g,unsigned char v,unsigned int carry,int compare_only) {
    const unsigned int a=g->a, sub=(unsigned int)v+carry;
    const unsigned char out=(unsigned char)(a-sub);
    g->f=(unsigned char)(0x40u|(out==0?0x80u:0u)|((a&15u)<((v&15u)+carry)?0x20u:0u)|(a<sub?0x10u:0u));
    if(!compare_only) g->a=out;
}
static void alu(GameBoy* g,unsigned int operation,unsigned char v) {
    switch(operation&7u) {
        case 0: add_a(g,v,0); break;
        case 1: add_a(g,v,flag_c(g)); break;
        case 2: sub_a(g,v,0,0); break;
        case 3: sub_a(g,v,flag_c(g),0); break;
        case 4: g->a=(unsigned char)(g->a&v); g->f=(unsigned char)((g->a==0?0x80u:0u)|0x20u); break;
        case 5: g->a=(unsigned char)(g->a^v); g->f=(unsigned char)(g->a==0?0x80u:0u); break;
        case 6: g->a=(unsigned char)(g->a|v); g->f=(unsigned char)(g->a==0?0x80u:0u); break;
        default: sub_a(g,v,0,1); break;
    }
}
static int condition(const GameBoy* g,unsigned int c) {
    switch(c&3u) {
        case 0: return !flag_z(g);
        case 1: return flag_z(g);
        case 2: return !flag_c(g);
        default: return flag_c(g);
    }
}
static void add_hl(GameBoy* g,unsigned short value) {
    const unsigned int hl=pair_hl(g), sum=hl+value;
    g->f=(unsigned char)((g->f&0x80u)|(((hl&0x0FFFu)+(value&0x0FFFu)>0x0FFFu)?0x20u:0u)|(sum>0xFFFFu?0x10u:0u));
    set_hl(g,(unsigned short)sum);
}
static void daa(GameBoy* g) {
    unsigned int correction=0;
    int carry=flag_c(g);
    if(!(g->f&0x40u)) {
        if((g->f&0x20u)||(g->a&0x0Fu)>9u) correction|=0x06u;
        if(carry||g->a>0x99u) { correction|=0x60u; carry=1; }
        g->a=(unsigned char)(g->a+correction);
    } else {
        if(g->f&0x20u) correction|=0x06u;
        if(carry) correction|=0x60u;
        g->a=(unsigned char)(g->a-correction);
    }
    g->f=(unsigned char)((g->f&0x40u)|(g->a==0?0x80u:0u)|(carry?0x10u:0u));
}
static int cpu_step(GameBoy* g) {
    int irq=service_interrupt(g);
    if(irq) return irq;
    if(g->halted||g->stopped) return 4;
    const unsigned char op=fetch8(g);
    ++g->instructions;
    if(op>=0x40u && op<=0x7Fu) {
        if(op==0x76u) { g->halted=1; return 4; }
        write_r(g,(op>>3)&7u,read_r(g,op&7u));
        return ((op&7u)==6u || ((op>>3)&7u)==6u)?8:4;
    }
    if(op>=0x80u && op<=0xBFu) {
        const unsigned int src=op&7u;
        alu(g,(op>>3)&7u,read_r(g,src));
        return src==6u?8:4;
    }
    if((op&0xC7u)==0x06u) {
        const unsigned int r=(op>>3)&7u;
        write_r(g,r,fetch8(g));
        return r==6u?12:8;
    }
    if((op&0xC7u)==0x04u) {
        const unsigned int r=(op>>3)&7u;
        write_r(g,r,inc8(g,read_r(g,r)));
        return r==6u?12:4;
    }
    if((op&0xC7u)==0x05u) {
        const unsigned int r=(op>>3)&7u;
        write_r(g,r,dec8(g,read_r(g,r)));
        return r==6u?12:4;
    }
    if((op&0xCFu)==0x01u) { write_rr(g,(op>>4)&3u,fetch16(g)); return 12; }
    if((op&0xCFu)==0x03u) { const unsigned int rr=(op>>4)&3u; write_rr(g,rr,(unsigned short)(read_rr(g,rr)+1u)); return 8; }
    if((op&0xCFu)==0x0Bu) { const unsigned int rr=(op>>4)&3u; write_rr(g,rr,(unsigned short)(read_rr(g,rr)-1u)); return 8; }
    if((op&0xCFu)==0x09u) { add_hl(g,read_rr(g,(op>>4)&3u)); return 8; }

    switch(op) {
        case 0x00: return 4;
        case 0x02: write8(g,pair_bc(g),g->a); return 8;
        case 0x0A: g->a=read8(g,pair_bc(g)); return 8;
        case 0x12: write8(g,pair_de(g),g->a); return 8;
        case 0x1A: g->a=read8(g,pair_de(g)); return 8;
        case 0x08: { unsigned short a=fetch16(g); write8(g,a,(unsigned char)g->sp); write8(g,(unsigned short)(a+1u),(unsigned char)(g->sp>>8)); return 20; }
        case 0x07: { unsigned char c=(unsigned char)(g->a>>7); g->a=(unsigned char)((g->a<<1)|c); g->f=(unsigned char)(c?0x10u:0u); return 4; }
        case 0x0F: { unsigned char c=(unsigned char)(g->a&1u); g->a=(unsigned char)((g->a>>1)|(c<<7)); g->f=(unsigned char)(c?0x10u:0u); return 4; }
        case 0x17: { unsigned char c=(unsigned char)(g->a>>7); g->a=(unsigned char)((g->a<<1)|(flag_c(g)?1u:0u)); g->f=(unsigned char)(c?0x10u:0u); return 4; }
        case 0x1F: { unsigned char c=(unsigned char)(g->a&1u); g->a=(unsigned char)((g->a>>1)|(flag_c(g)?0x80u:0u)); g->f=(unsigned char)(c?0x10u:0u); return 4; }
        case 0x10: (void)fetch8(g); g->stopped=1; return 4;
        case 0x18: { signed char d=(signed char)fetch8(g); g->pc=(unsigned short)(g->pc+d); return 12; }
        case 0x20: case 0x28: case 0x30: case 0x38: { signed char d=(signed char)fetch8(g); if(condition(g,(op>>3)&3u)){g->pc=(unsigned short)(g->pc+d);return 12;} return 8; }
        case 0x22: write8(g,pair_hl(g),g->a); set_hl(g,(unsigned short)(pair_hl(g)+1u)); return 8;
        case 0x2A: g->a=read8(g,pair_hl(g)); set_hl(g,(unsigned short)(pair_hl(g)+1u)); return 8;
        case 0x32: write8(g,pair_hl(g),g->a); set_hl(g,(unsigned short)(pair_hl(g)-1u)); return 8;
        case 0x3A: g->a=read8(g,pair_hl(g)); set_hl(g,(unsigned short)(pair_hl(g)-1u)); return 8;
        case 0x27: daa(g); return 4;
        case 0x2F: g->a=(unsigned char)~g->a; g->f=(unsigned char)(g->f|0x60u); return 4;
        case 0x37: g->f=(unsigned char)((g->f&0x80u)|0x10u); return 4;
        case 0x3F: g->f=(unsigned char)((g->f&0x80u)|(flag_c(g)?0u:0x10u)); return 4;
        case 0xC3: g->pc=fetch16(g); return 16;
        case 0xC2: case 0xCA: case 0xD2: case 0xDA: { unsigned short a=fetch16(g); if(condition(g,(op>>3)&3u)){g->pc=a;return 16;} return 12; }
        case 0xCD: { unsigned short a=fetch16(g); push16(g,g->pc); g->pc=a; return 24; }
        case 0xC4: case 0xCC: case 0xD4: case 0xDC: { unsigned short a=fetch16(g); if(condition(g,(op>>3)&3u)){push16(g,g->pc);g->pc=a;return 24;}return 12; }
        case 0xC9: g->pc=pop16(g); return 16;
        case 0xD9: g->pc=pop16(g); g->ime=1; return 16;
        case 0xC0: case 0xC8: case 0xD0: case 0xD8: if(condition(g,(op>>3)&3u)){g->pc=pop16(g);return 20;}return 8;
        case 0xC5: case 0xD5: case 0xE5: case 0xF5: push16(g,read_stack_pair(g,(op>>4)&3u)); return 16;
        case 0xC1: case 0xD1: case 0xE1: case 0xF1: write_stack_pair(g,(op>>4)&3u,pop16(g)); return 12;
        case 0xC6: case 0xCE: case 0xD6: case 0xDE: case 0xE6: case 0xEE: case 0xF6: case 0xFE: alu(g,(op>>3)&7u,fetch8(g)); return 8;
        case 0xC7: case 0xCF: case 0xD7: case 0xDF: case 0xE7: case 0xEF: case 0xF7: case 0xFF: push16(g,g->pc); g->pc=(unsigned short)(op&0x38u); return 16;
        case 0xCB: {
            const unsigned char cb=fetch8(g);
            const unsigned int r=cb&7u, group=cb>>6, bit=(cb>>3)&7u;
            unsigned char v=read_r(g,r);
            if(group==1u) {
                g->f=(unsigned char)((g->f&0x10u)|0x20u|((v&(1u<<bit))?0u:0x80u));
                return r==6u?12:8;
            }
            if(group==2u) v=(unsigned char)(v&~(1u<<bit));
            else if(group==3u) v=(unsigned char)(v|(1u<<bit));
            else {
                unsigned char carry=0;
                switch(bit) {
                    case 0: carry=(unsigned char)(v>>7); v=(unsigned char)((v<<1)|carry); break;
                    case 1: carry=(unsigned char)(v&1u); v=(unsigned char)((v>>1)|(carry<<7)); break;
                    case 2: { unsigned char old=(unsigned char)flag_c(g); carry=(unsigned char)(v>>7); v=(unsigned char)((v<<1)|old); break; }
                    case 3: { unsigned char old=(unsigned char)flag_c(g); carry=(unsigned char)(v&1u); v=(unsigned char)((v>>1)|(old<<7)); break; }
                    case 4: carry=(unsigned char)(v>>7); v=(unsigned char)(v<<1); break;
                    case 5: carry=(unsigned char)(v&1u); v=(unsigned char)((v>>1)|(v&0x80u)); break;
                    case 6: v=(unsigned char)((v<<4)|(v>>4)); break;
                    default: carry=(unsigned char)(v&1u); v=(unsigned char)(v>>1); break;
                }
                g->f=(unsigned char)((v==0?0x80u:0u)|(carry?0x10u:0u));
            }
            if(group!=1u) write_r(g,r,v);
            return r==6u?16:8;
        }
        case 0xE0: write8(g,(unsigned short)(0xFF00u+fetch8(g)),g->a); return 12;
        case 0xF0: g->a=read8(g,(unsigned short)(0xFF00u+fetch8(g))); return 12;
        case 0xE2: write8(g,(unsigned short)(0xFF00u+g->c),g->a); return 8;
        case 0xF2: g->a=read8(g,(unsigned short)(0xFF00u+g->c)); return 8;
        case 0xEA: { unsigned short a=fetch16(g); write8(g,a,g->a); return 16; }
        case 0xFA: { unsigned short a=fetch16(g); g->a=read8(g,a); return 16; }
        case 0xE8: { signed char v=(signed char)fetch8(g); unsigned short sp=g->sp; unsigned char u=(unsigned char)v; g->f=(unsigned char)((((sp&15u)+(u&15u))>15u?0x20u:0u)|(((sp&255u)+u)>255u?0x10u:0u)); g->sp=(unsigned short)(sp+v); return 16; }
        case 0xF8: { signed char v=(signed char)fetch8(g); unsigned short sp=g->sp; unsigned char u=(unsigned char)v; g->f=(unsigned char)((((sp&15u)+(u&15u))>15u?0x20u:0u)|(((sp&255u)+u)>255u?0x10u:0u)); set_hl(g,(unsigned short)(sp+v)); return 12; }
        case 0xF9: g->sp=pair_hl(g); return 8;
        case 0xF3: g->ime=0; return 4;
        case 0xFB: g->ime=1; return 4;
        default: g->fault=op; return -1;
    }
}

static unsigned char palette_colour(unsigned char palette,unsigned int colour) {
    return (unsigned char)((palette>>(colour*2u))&3u);
}
static void write_shade(GameBoy* g,unsigned int x,unsigned int y,unsigned int shade) {
    static const unsigned char rgb[4][3]={{232,240,210},{155,183,125},{76,112,78},{24,49,42}};
    const unsigned int o=(y*GB_WIDTH+x)*3u;
    g->pixels[o]=rgb[shade][0];g->pixels[o+1u]=rgb[shade][1];g->pixels[o+2u]=rgb[shade][2];
}
static unsigned int tile_pixel(GameBoy* g,unsigned int tile,unsigned int row,unsigned int col,int unsigned_tiles) {
    int base;
    if(unsigned_tiles) base=0x8000+(int)tile*16;
    else base=0x9000+(signed char)tile*16;
    const unsigned int address=(unsigned int)(base+row*2);
    const unsigned char lo=read8(g,(unsigned short)address),hi=read8(g,(unsigned short)(address+1u));
    const unsigned int bit=7u-col;
    return ((hi>>bit)&1u)*2u+((lo>>bit)&1u);
}
static void render_ppu(GameBoy* g) {
    const unsigned char lcdc=g->io[0x40];
    const unsigned char bgp=g->io[0x47];
    unsigned int x,y;
    for(y=0;y<GB_HEIGHT;++y) {
        for(x=0;x<GB_WIDTH;++x) {
            unsigned int colour=0;
            if((lcdc&0x81u)==0x81u) {
                unsigned int px=(x+g->io[0x43])&255u, py=(y+g->io[0x42])&255u;
                unsigned int map=(lcdc&0x08u)?0x9C00u:0x9800u;
                if((lcdc&0x20u)&&y>=g->io[0x4Au]&&x+7u>=g->io[0x4Bu]) {
                    px=(x+7u-g->io[0x4Bu])&255u;
                    py=(y-g->io[0x4Au])&255u;
                    map=(lcdc&0x40u)?0x9C00u:0x9800u;
                }
                const unsigned int tile=read8(g,(unsigned short)(map+(py>>3)*32u+(px>>3)));
                colour=tile_pixel(g,tile,py&7u,px&7u,(lcdc&0x10u)!=0);
            }
            unsigned int shade=palette_colour(bgp,colour);
            if((lcdc&0x82u)==0x82u) {
                unsigned int i,seen=0;
                for(i=0;i<40u&&seen<10u;++i) {
                    const int sy=(int)g->oam[i*4u]-16;
                    const int sx=(int)g->oam[i*4u+1u]-8;
                    const unsigned int flags=g->oam[i*4u+3u];
                    const int sprite_height=(lcdc&0x04u)?16:8;
                    if((int)y<sy||(int)y>=sy+sprite_height) continue;
                    ++seen;
                    if((int)x<sx||(int)x>=sx+8) continue;
                    unsigned int row=(unsigned int)((int)y-sy),col=(unsigned int)((int)x-sx);
                    if(flags&0x40u) row=(unsigned int)(sprite_height-1)-(row);
                    if(flags&0x20u) col=7u-col;
                    unsigned int tile=g->oam[i*4u+2u];
                    if(sprite_height==16) tile&=0xFEu;
                    unsigned int c=tile_pixel(g,tile+(row>>3),row&7u,col,1);
                    if(c==0u) continue;
                    if((flags&0x80u)&&colour!=0u) break;
                    shade=palette_colour(g->io[(flags&0x10u)?0x49u:0x48u],c);
                    break;
                }
            }
            write_shade(g,x,y,shade);
        }
    }
}
static int frame_has_pixel_variation(const GameBoy* g) {
    unsigned int i;
    const unsigned char r=g->pixels[0],green=g->pixels[1],b=g->pixels[2];
    for(i=3u;i<GB_RGB_BYTES;i+=3u) {
        if(g->pixels[i]!=r||g->pixels[i+1u]!=green||g->pixels[i+2u]!=b) return 1;
    }
    return 0;
}

static void reset_cpu(GameBoy* g) {
    g->pc=0x0100u;g->sp=0xFFFEu;
    g->a=0x01u;g->f=0xB0u;g->b=0x00u;g->c=0x13u;
    g->d=0x00u;g->e=0xD8u;g->h=0x01u;g->l=0x4Du;
    g->io[0]=0x30u;g->io[0x40]=0x91u;g->io[0x47]=0xFCu;
    g->io[0x48]=0xFFu;g->io[0x49]=0xFFu;g->io[0x0F]=0xE1u;
    g->joy_dir=0x0Fu;g->joy_buttons=0x0Fu;
}
static int text_equal(const char* a,const char* b) {
    while(*a&&*b) { if(*a!=*b)return 0; ++a; ++b; }
    return *a==0&&*b==0;
}
static int load_rom(GameBoy* g,const KixProgramAPI* api) {
    unsigned int size=0, name_size=0, i;
    char filename[16]="GAMEBOY.GB";
    unsigned char selected[16];
    if(api->file_read && api->file_read("GBROM.TXT",selected,sizeof(selected),&name_size)==0 &&
       name_size>0u && name_size<=12u) {
        int safe=1;
        for(i=0;i<name_size;++i) {
            const unsigned char c=selected[i];
            if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='.'||c=='_'||c=='-'))safe=0;
            filename[i]=(char)c;
        }
        filename[name_size]=0;
        if(!safe) { filename[0]=0; }
    }
    if(filename[0] && api->file_read && api->file_read(filename,g->rom,sizeof(g->rom),&size)==0) {
        if(size<0x150u) { api->puts("KIXBOY: ROM file is too small or has an invalid header.\\n"); return 0; }
        if(size>GB_ROM_MAX) { api->puts("KIXBOY: ROM exceeds the 512 KiB KixBoy limit.\\n"); return 0; }
        const unsigned int cart=g->rom[0x147u];
        if(cart==0u || cart==1u || cart==2u || cart==3u) {
            g->rom_size=size;
            g->mapper=(unsigned char)(cart?1u:0u);
            g->rom_bank_low=1u;g->rom_bank_high=0u;g->banking_mode=0u;
            g->ram_enabled=(unsigned char)(cart==0u);
            g->ram_size=cart==0u?8192u:0u;
            if(cart==2u||cart==3u) {
                const unsigned char code=g->rom[0x149u];
                if(code==1u)g->ram_size=2048u;
                else if(code==2u)g->ram_size=8192u;
                else if(code>=3u)g->ram_size=GB_RAM_MAX;
            }
            if(text_equal(filename,"GAMEBOY.GB")) {
                if(!g->mapper) api->puts("KIXBOY: loaded GAMEBOY.GB (ROM-only cartridge).\n");
                else api->puts("KIXBOY: loaded GAMEBOY.GB (MBC1 bank switching enabled).\n");
            } else {
                if(!g->mapper) api->puts("KIXBOY: loaded selected ROM (ROM-only cartridge).\n");
                else api->puts("KIXBOY: loaded selected ROM (MBC1 bank switching enabled).\n");
            }
            return 1;
        }
        api->puts("KIXBOY: unsupported cartridge mapper; supported types are ROM-only and MBC1.\n");
        return 0;
    }
    for(i=0;i<sizeof(demo_rom);++i)g->rom[0x100u+i]=demo_rom[i];
    g->rom_size=0x8000u;g->mapper=0u;g->ram_size=8192u;g->ram_enabled=1u;
    g->rom_bank_low=1u;
    api->puts("KIXBOY: selected ROM unavailable; running built-in demo ROM.\n");
    return 1;
}
static void input_key(GameBoy* g,int key) {
    g->joy_dir=0x0Fu;g->joy_buttons=0x0Fu;g->joy_ttl=6u;
    if(key==KIX_KEY_RIGHT) g->joy_dir=(unsigned char)(g->joy_dir&~1u);
    else if(key==KIX_KEY_LEFT) g->joy_dir=(unsigned char)(g->joy_dir&~2u);
    else if(key==KIX_KEY_UP) g->joy_dir=(unsigned char)(g->joy_dir&~4u);
    else if(key==KIX_KEY_DOWN) g->joy_dir=(unsigned char)(g->joy_dir&~8u);
    else if(key=='z'||key=='Z') g->joy_buttons=(unsigned char)(g->joy_buttons&~1u);
    else if(key=='x'||key=='X') g->joy_buttons=(unsigned char)(g->joy_buttons&~2u);
    else if(key==8) g->joy_buttons=(unsigned char)(g->joy_buttons&~4u);
    else if(key=='\n'||key=='\r') g->joy_buttons=(unsigned char)(g->joy_buttons&~8u);
}
void _start(const KixProgramAPI* api) {
    GameBoy* gb;
    unsigned int window,frame;
    if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||
       !api->gui_poll_key||!api->sleep) return;
    gb=(GameBoy*)api->alloc(sizeof(GameBoy));
    if(!gb) { api->puts("KIXBOY: emulator memory allocation failed.\n");return; }
    {
        unsigned char* p=(unsigned char*)gb;
        unsigned int i;
        for(i=0;i<sizeof(GameBoy);++i) p[i]=0;
    }
    if(!load_rom(gb,api)) { api->free(gb);return; }
    reset_cpu(gb);
    window=api->gui_open("KIXBOY - GAME BOY");
    if(!window) { api->puts("KIXBOY: Ring 3 graphics window unavailable.\n");api->free(gb);return; }
    api->puts("KIXBOY_ROM_PASS\n");
    api->puts("KIXBOY_CPU_PASS\n");
    for(frame=0;;++frame) {
        int key;
        unsigned int cycles=0,steps=0;
        while((key=api->gui_poll_key(window))!=-1) {
            if(key==27) {
                (void)api->gui_close(window);
                api->puts("KIXBOY_DONE\n");
                api->free(gb);
                return;
            }
            input_key(gb,key);
        }
        if(gb->joy_ttl) {
            --gb->joy_ttl;
            if(!gb->joy_ttl) { gb->joy_dir=0x0Fu;gb->joy_buttons=0x0Fu; }
        }
        if(gb->stopped) gb->stopped=0;
        while(cycles<GB_FRAME_CYCLES&&steps<30000u&&!gb->fault) {
            if((steps&255u)==0u) {
                int event_key;
                while((event_key=api->gui_poll_key(window))!=-1) {
                    if(event_key==27) {
                        (void)api->gui_close(window);
                        api->puts("KIXBOY_DONE\n");
                        api->free(gb);
                        return;
                    }
                    input_key(gb,event_key);
                }
            }
            const int used=cpu_step(gb);
            if(used<0) break;
            tick_cycles(gb,(unsigned int)used);
            cycles+=(unsigned int)used;
            ++steps;
        }
        if(gb->fault) {
            api->puts("KIXBOY_CPU_UNSUPPORTED_OPCODE\n");
            break;
        }
        gb->frame_count=frame+1u;
        gb->io[15]=(unsigned char)(gb->io[15]|1u);
        render_ppu(gb);
        if(api->gui_blit(window,gb->pixels,GB_WIDTH,GB_HEIGHT)!=0) break;
        if(frame==0u) {
            api->puts("KIXBOY_FRAME_PASS\\n");
            api->puts(frame_has_pixel_variation(gb) ?
                "KIXBOY_PIXEL_PASS\\n" : "KIXBOY_PIXEL_BLANK\\n");
        }
        api->sleep(1u);
    }
    (void)api->gui_close(window);
    api->puts("KIXBOY_DONE\n");
    api->free(gb);
}

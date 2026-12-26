// Prints the RNG primitives for the cross-platform check: the host build is diffed against LuaJIT
// (tests/parity/ref.txt), the PSP build (AUTOTEST) is diffed against the host. Floats print with %.17g.
#include <stdio.h>
#include "ljrng.h"
#include "parity_dump.h"

void parity_dump(FILE *out)
{
  const char *seeds[]={"TUTORIAL","ABCD1234","7LB2WVPK","11111111","ZZZZZZZZ","TESTSEED","5N6DLPZW","A"};
  const char *keys[]={"Joker1","Joker1sho1","Joker2","shuffle1","boss","cdt1","rarity1sho","edisho1","Voucher1","Tag1","stdset1","front","lucky_mult","misprint","soul_Tarot1","Planet1ar1","Tarotbuf1","lucky_money","erratic","Joker1buf1","seed"};
  for(int s=0;s<8;s++){
    pr_set_seed(seeds[s]);
    fprintf(out,"SEED\t%s\t%.17g\n",seeds[s],pseudohash(seeds[s]));
    for(int k=0;k<21;k++) for(int r=0;r<3;r++){
      double sd=pseudoseed(keys[k]);
      fprintf(out,"PS\t%s\t%.17g\n",keys[k],sd);
      lj_randomseed(sd);
      double a=lj_random(); int b=lj_random_range(1,100); int c=lj_random_n(7);
      fprintf(out,"RF\t%.17g\t%d\t%d\n",a,b,c);
    }
    int l[52]; for(int i=0;i<52;i++) l[i]=i+1;
    pseudoshuffle_int(l,52,pseudoseed("shuffle1"));
    fprintf(out,"SH\t"); for(int i=0;i<52;i++) fprintf(out,i?",%d":"%d",l[i]); fprintf(out,"\n");
  }
  double xs[]={0,1,0.5,123.456,1e-9,0.123456789012345,3.14159,1e6,-7.5};
  for(int i=0;i<9;i++){ lj_randomseed(xs[i]); double a=lj_random(); int b=lj_random_range(1,1000000); int c=lj_random_range(-5,5);
    fprintf(out,"RS\t%.17g\t%.17g\t%d\t%d\n",xs[i],a,b,c);}
}

"""Firmer lines for the packed Calima: shoulder crease and hollow flanks, scoops behind the doors, thick arch lips, real shut lines.
It moves the outer skin of all three distances with one field, so nothing jumps where they change, and cuts edges in where a line has to be sharp.
Glass, lamps, cabin, pivots, wheels and the tail hardware stay where they are. New faces take the place of faces nobody can see.
Usage: python3 calima_form.py old/Calima.phv new/Calima.phv [--check]        (Python 3.11+ and NumPy; old: what calima.py makes)
"""
import argparse
import base64
import heapq
import struct
import zlib
from pathlib import Path

import numpy as np

TURN = np.array([-1., -1., 1.])         # the space of the car (ahead +X, right +Y) and that of its meshes
GLASS, TRIM, GLOSS, PAINT = 1, 2, 10, 11
# Faces of the finest form that nobody can see, from outside (1400 rays from each, doors shut and open, glass taken as air) or from anywhere in the
# cabin (1100 more). None of them is glass, a lamp or a tyre. New faces take their place, so the car stays inside the limits of the game. One bit a face in the order of the file, zlib, base85.
SPARE = (
    'c-rk;3wRXOz5mb5K88FeBq<4n>=La6LS-R7um&=OK#12zq*<U)nxOJf+epz~UcwCF6|G()SFhk#B_e#Lv6_^&iYV@s%l)L43YN=-79{Hv_&^c}VK<N6bI-hXXE*!G!$3dg_kG!&nLUsH`Jey!{r~68'
    '$pN?uNN&BU{E4~SP~=n$=+L3#Dx)HJ@SYIx2M=WE<ngW+{7C_D?ttg{00dBiayMx<B#Yk#Kvgvw@C6coVewxY{_6@VGhg|pcxYYAhm{nUQv{F{bITGk#CC{HtN>z3^z@>fp=)Q=3v1ZSR!t!RFlldI'
    'kQJUG-w}5T<fg;a7EJ;|AU4OVH*`S1u)!slN~IH}%B{HutV>{rzo@&2g_Cj1eGkHE)=(>vu~E7G{`)`=gA{-2GWcoDY>hN*m~!N*$zi@KjZX<+h9p%r)$l$v0@P@-'
    '3}L@x>ox{I2vkA=!f;2(FUpshQv2GedeMk6Tuws*(}X0n$oUac&7P`N+S8)uN8NCVO_d5Z|DE*9@HeX>7s0kDMwHw=>kp{qJgf(pXj7`g&$<d~eZr=J6LReglo@};y>g!~+g;fVaQK^(?h?zz49^ak'
    'jJw>7E?Cl7LjfvEUGMkH7AqJhV+jk?0=z@F0O2dn3za;Wo|dXjY{nuZ7xh~!X+h4!eg5G<vp{Xn(PTSQB!I6(baBK(qH;&mYq1n=Ad=DUc_n}q%T)T~f}A)$J?m{+YNrh6dM8+Xcdg@!fM)E<n8Ok*'
    '$=Hl*^lDYtgrXr@3J5W>Gw)$*-E_A9fyHN8p(ujby48Nay%h5!D|Py&FB)Ls!usv?)ne-'
    'NqWM^V9xq7diq@by_SRBqv`svB`e?SjY_+}IE*ch@_u`LLx*mQG{SA_2>Y(<nUQ_#*edN>i_1nd6As?B8*`g#N<--j)8|^m`5N3~cmq}OY_!lC*sm-pi6u%A?%9o=hW!9sPI+4=BAe0t36%8vT8RvP'
    '9mdaiL2)^eoCISTTNV>+XY2-ulU}$3Q&g4-'
    '*hLu&ZKVrMuooe+ZPGFsy#xTTfL`Am_e^T4;(*r5!W+$u_0w^eMSG=r8DY^JDth@C{^g>#F%{815NHZ81Ul{#9*Ba>GEFpRT*P>d&rvmZkOa4k}>LHUq9+$ok^g9y=b|M?aCM2$EiELY`d1=L%dzGY'
    'CIS)cS5j1eq=PC}8*A^atc1U$f${-'
    'qt;M)#9s8g4#KDIk`RPl%vJ1%XjSg&^o&udJKH9~e`8E6>n(?L9p_1*0&q=Df<9+Gf3=dBobBTPYE(5@L0`D|HM9j~eT%OBHF?z`KV&%g+#NUaumgzReAgbq+GehcE4Rv*759SnYEEPkWK&&_DV1S>'
    'W!!hXNlZt^1P+<;n$L+GUWV!({8{0yIr+B9D6@?G;aeC%%P07Kl57+xM+7PLF59T;2}>M2|ie&a)hU9)a`ue_~HGo>UOeV1dpo6f<5^>1#E<B2nV)5Lv9<=twZY8N{rQC1sOE3=*jx$fdkdt|cx6Nh'
    '|^x}jqG%k{VaS`^7-o$(e6lSVbJJt9lRHJ~z|zxZHkv3-_QG*p+&+>Hf)Aji^$W7%}gIJeJgb4#Q~!q8-'
    'oFZz;suD+vQ5&+w2O`I7$EvbP}Yp8d0sJ}|jU#sKJ_<qMp?c7m`>BY!l`hd<a2={kYFmlF{Yy@c8wQumVLXPI?29{I;KpYzd&p{%THal`<nR5n@<vRCyTK6+%)+OwztKfHL3Be(Tp(V)e8AQ)a;3O&'
    'c9vim8nIZEo^Ocq62jh!uh4O*Cp{<G#8O(#4-IEU|&wlgm53sS*MGr1S3tuM(M_}@s`lbIK)ePiZA(kAWz5QTAk0%i<3^dYeyTyegQM>3c7)UjBN~HFq`T#Qxxjx29eO!p=3F;Fuco-xGbN4uv$U<^'
    'Q26#xk9*PJ1THZuMoRKvhKXI~rmSdIcG48WE>nzU+58|3Gt#fc_DRLDd?z9wP8-'
    'txLJ5URC)~mAqVF(`!UQJLjrLz48Pwv?DurHu#FRFk+C7<VJKz70ylDU_7fJqxXF>9H2qSK(Hb?o%decHX3`$6WA!-}A#g$f%B*DSarSAcy}@%pP>T?-'
    'egbd<9(EiibU{CI#fiP$JLN=V+#hfX+QO>uY^#+pCSda*cZSdI^*Ws(&`(pMf{tX6fmy2e4h`>a?rv0sj4$;e|Xe4I@(;Uf5}f)rL9uLjY<(M3&eHixLCRpKB_Py7zzMoH^~42Q=21AT^2rw4hOk0B'
    'R-'
    'Y+iBaaT|3AeT_!4kXC5yJo%5eJ~1+QcEwQ0@y#D(9pt>0^H&a;KSKX>;9+rWYp2JH(ENDnp1&+;+al1Gd~vjVt!lIUYYXD0HF;1|6Ivy%uXIqKB9DtZTRj&i+w*wqsmT+$J8Ey2Lgl88Khu!vay@zb'
    'm>o6ZGS0Jxi%P7kjNgXGvB17y`dxJ5CR|ZkDnf^cuR4fbw|yq_%y=Rb8z<=xhcAeNb|Qxdd8J}HaD@D@R~p#O0dcbzopUrae}o6Vc=t^+j>{;ER3Ek!vH(5z#pg9xw_+jfXfG!g+JUy=yKh}ryiy(K'
    '8Y+O8G4=}mAaYwx|BY-?fSE4NcuM4m-'
    '6L0Zbl%?IN%Ix&KF0hdZ$nPon)tIE^0vN?7QKX8$_1dUSwJ{@YyeDpfmfXR1kzP<<Iry^a}SWa<hH2<hfwvLWgcx%b~o@nXSJxzMHrYERu*V%sS8*urjDG1x+n$C<mqV#@O(8X?6Nf*N5wjf`7ja@J'
    'X;m&xj87=BawC1x9~s;kmI_&W$44SK$P}Id08q+yUIW%%z%^Ae&%S3)SQ(gZ0mMqQ#j^f*Y4zhKs~jyae8fjW`GIIuKB$EtN=sSyjV8tRi{WtR;QGJbn|$sSYGiesjevp<fGgW^Kw-'
    '|l%<cC=F3GMH^i)%k>bbV`{l{2#o0$Dj^%|)wAeuCH@`3`#&kdPiQkMmHPwfDsYD5I-GI;-q7`%ucw94&*Oj0{hYlT~kj{g#Ok4~nn!Cg=LlF-'
    '2ICu3guSo8zY$|HGhNZ7CmfTV53&(HPyYm_WSzj+k!^vJ<6*_e2(4nJuFp6{MC&aZdzF-YMf(95O07K}T+;!;Cp+kp`YXydNDY_C=#MO^g_Eg&KsH-PhEb{#)i;gHz_6trHKL}QNbz1=hlMrJ8<7VD'
    'mt6p2>w`pvo^gO$pfl|%x{C9?q;u-`Z>(srqK}qv%>J?pTKC$hBoTm|JL6ay&61@96OfHt4N(4JDjh6O92fQw(mV0O2@W-'
    '>&_|n|cp*~IgpB<akEvnirCqzNEEE)IVh1Y{?pzu#qoiXUqf^=iNDv&oJFp2?3MS_))3_K-'
    '~Ejzy*;(D`bIcUdkO0;V8yP0wt7By?&bTr5}G!xztKTXm;5qJ2V1OIxE`=HUx_v73Dpu+oxw`hH=_6V%5g6j%D#3VI(tIs+ADYjg(EQDq3OXDF&Tu7q~d_<n?jofs0+&W<(6?LoJhEX$k@t^wE^e0J'
    'O3v;MGjr)YK?pi5U{0Cz7`MzGu=r6leAGibRM*A0B<cTSTzSa9zhmMf5AbTHp^E<}in&@fL`>#4vsi}0&Oq;k)AYgpFlaHL<jF5ZC*BghOe9q%R?-b5@%*7#euEDEjqwai<b3Hb(d2h710-<-'
    '`tDkt;HzBPu@m9y?kEUd;Tu!(gJQ$|TJ%E;18-T}w(spg<tvSstL*B%^lf@Hc*GR71-'
    '2ngYX?J~MIZ~+jOh%ny5AT9M${C;OwYl)U%9f~n7x+&@0SNIwL*1i>pd391LWt>h;z4MuP8JVsiQ?Xfpc7$&1_QyNdYx2sghY;2*TKIQa{DrkDYglzxf!>VQhyg<5KTxYH;{z1=_5%<$<Ej>CyQIn5'
    '6ZujXJM?HyqNhSz!<6sM&xFGyk!xP*?dh-'
    '$@m45uYvWePrvfg7ah%)I^ICPYMWn4*rq;nqheF>zqobV<qs<Trv{MULn}S29z>OCD`9X#^X<RMO?Yj+fvn<Z{2y;+D;?a9U@9kwN+B&2<&Eup`N+)lGeLxHe&ryPlIZl?$a|g-'
    'HCG#;KtYiy9)<H1vWD2Oo(t#f>eWsh3(_7k5vH|7XqU!EUm4S|MVxe$lhGc6KyYbYzAK+V#x8yE>bSnw2Cm`VbqQ>Lmq?)Yt$BI2^t`<BE4FTyK3~qeVf+g7dE3F!JuJ&!uJQ<Jt&ksOveSe5mWS4f'
    '2hhd%VUQqb*sq4cUhWRt|30^iWQPwrv41lz#DTa4E{gnS>9~Dg9Q*4hmqspPK71p9tBE_Nz5MGr?VZa`9Xup&w|}W)Q$zU?kME=_YU%`w=Q9`OfUIVBNPg|*IUPj*=${KZdMXC+;$*_xr#=_|LBA^&'
    '*~Ej-wnUlE9xe{(6Ea}tCgJ8)H9#xxS`GT<RUHEZ_WEnG;hL7t_(-D-%eYkZvF(*q$>PH#ZKkGV7=ZjtxSywAV8mTJu<8XK((?F1Xjlx-'
    '6Dt7fC=)!Gn<4h+w2h=NlD%!MJhK7m@a9oZ{pWOWpw6#;p(P^2(I*#mopd%I=sFI>_p%@D$jO>o*U*X<@Qf*la#Oc$TekH4X>>(A9Ea%UurOyGX+Hj&pm_}8;8=&}%Iaf<#k-dO*A4FvKNZQ|-'
    'mVU_2-c&}C&pzoI*fC%#%e#k@Jay5Me<5m&pn`69hK9~qnf(On|w`8PbMa}Vn=5itF=1&jmpKmME*M4$jEgOhsuEPJiY}hgcyW67dgXQ+;{PxwUcnTBF3GM`p%SAD?{aN_s#7ti-'
    '|}jFpumS9XEouVooC8n_tDr$4R$y%`pstcs#0yPw2hGBWCaS-{feHaFxPnlIE4+Y*51Kq$gwDvsKV>(LjkL*-mRu@G+DtdZ(&>>05&!v-'
    '!TN{=Tk;Hc9aF4`1B$Z`6uIx72EAhX+cGC8g8AKUU5lcWo;VxhKj%KSQKHUv>A9+Nzuk7~+U<OsfW2TNdMXe2aRxrA;*n>(47RA;S;3Cgp71)AHhwu~6ky8ZIo6Hr!gm$U=_h#AB^+>!<8>;W+!Sc='
    'EF8d9D*VP9k(TRaSpRlmH)?CTxbkcPVst)1Ey)VJCZ3vz~*iNe(E&@TH@dU1*$?gw6QMVwiGServ`OHkgR^Sha^0D_eOJpy7CQ7xke4@yKBjB6*4~*MzJB6n)cd@>iTQmN1Tp#a*r2U=RZja`mp?2c'
    '#}m<(M!sOPvhT4-71KuB;!o#1_G!3y?utgM+)w=7SL?Q^eVg;(Ncx5Z_-y%JnCI^y=YAss0~bC2dy'
)
ROOM = 210100, 54980                    # faces of the first two forms: check_calima.py wants more than 210,000 and less than 55,000
WHEELS = ((132.86, 40.93), (-165.5, 40.93))


def unit(a):
    return a/np.maximum(np.linalg.norm(a, axis=-1, keepdims=True), 1.e-12)


def ramp(a, b, t):
    u = np.clip((t-a)/(b-a), 0., 1.)
    return u*u*(3.-2.*u)


def spline(x, knots, values):
    """Through all the knots without a corner; level beyond them."""
    k, v = np.asarray(knots, float), np.asarray(values, float)
    m = np.gradient(v, k)
    x = np.clip(x, k[0], k[-1])
    i = np.clip(np.searchsorted(k, x, 'right')-1, 0, len(k)-2)
    h = k[i+1]-k[i]
    u = (x-k[i])/h
    return (1+2*u)*(1-u)**2*v[i]+u*(1-u)**2*h*m[i]+u*u*(3-2*u)*v[i+1]+u*u*(u-1)*h*m[i+1]


class Sheet:
    """One finish of one part, in the space of the car."""
    def __init__(self, v, lods, pivot):
        self.p, self.n, self.t = v[:, :3]*TURN+pivot, v[:, 3:6]*TURN, v[:, 6:9]*TURN
        self.r, self.f = v[:, 9:12].copy(), [np.asarray(i, np.int64) for i in lods]
        self.fixed = np.zeros(len(v), bool)           # already where it belongs

    def split(self, lod, where):
        """New points on edges. where: for the two ends of each edge how far along, or not a number. It sees each edge the same way from both sides."""
        f = self.f[lod]
        e = f[:, [[0, 1], [1, 2], [2, 0]]].reshape(-1, 2)
        d = self.p[e[:, 0]]-self.p[e[:, 1]]
        turn = np.where(d[:, 0] != 0, d[:, 0], np.where(d[:, 1] != 0, d[:, 1], d[:, 2])) > 0
        e[turn] = e[turn][:, ::-1]
        edges, back = np.unique(e, axis=0, return_inverse=True)
        s = where(self.p[edges[:, 0]], self.p[edges[:, 1]])
        new = np.isfinite(s)
        if not new.any():
            return
        a, b, q = edges[new, 0], edges[new, 1], s[new][:, None]
        at = np.full(len(edges), -1)
        at[new] = len(self.p)+np.arange(new.sum())
        def mix(x):
            return np.concatenate((x, x[a]*(1-q)+x[b]*q))
        hand = np.concatenate((self.r[:, 0], self.r[a, 0]))
        self.p, self.n, self.t, self.r = mix(self.p), unit(mix(self.n)), unit(mix(self.t)), mix(self.r)
        self.r[:, 0] = hand
        self.fixed = np.concatenate((self.fixed, self.fixed[a]))
        m = at[back.ravel()].reshape(-1, 3)
        many = (m >= 0).sum(1)
        out = [f[many == 0]]
        for k in range(3):
            i, j = (k+1) % 3, (k+2) % 3
            one = (many == 1) & (m[:, k] >= 0)
            x = m[one, k]
            out += [np.column_stack((f[one, k], x, f[one, j])), np.column_stack((x, f[one, i], f[one, j]))]
            two = (many == 2) & (m[:, j] < 0)
            o, x, y, c = f[two, k], m[two, k], m[two, i], f[two, j]
            short = (np.linalg.norm(self.p[o]-self.p[y], axis=1) < np.linalg.norm(self.p[x]-self.p[c], axis=1))[:, None]
            out += [np.column_stack((x, f[two, i], y)), np.where(short, np.column_stack((o, x, y)), np.column_stack((o, x, c))),
                    np.where(short, np.column_stack((o, y, c)), np.column_stack((x, y, c)))]
        g, x = f[many == 3], m[many == 3]
        out += [np.column_stack(c) for c in ((g[:, 0], x[:, 0], x[:, 2]), (x[:, 0], g[:, 1], x[:, 1]), (x[:, 2], x[:, 1], g[:, 2]), (x[:, 0], x[:, 1], x[:, 2]))]
        self.f[lod] = np.concatenate(out)

    def take(self, other):
        """The faces of another sheet and the points they need."""
        used, back = np.unique(np.concatenate([f.ravel() for f in other.f]), return_inverse=True)
        ends = np.cumsum([0]+[f.size for f in other.f])
        self.f = [np.concatenate((f, back.ravel()[a:b].reshape(-1, 3)+len(self.p))) for f, a, b in zip(self.f, ends, ends[1:])]
        for name in ('p', 'n', 't', 'r', 'fixed'):
            setattr(self, name, np.concatenate((getattr(self, name), getattr(other, name)[used])))

    def add(self, points, normals, lods, uv=(1., .965, .5)):
        """A band of rows and columns that already lies where it should. normals: roughly the side it is seen from."""
        r, c = points.shape[:2]
        k = np.arange(r*c).reshape(r, c)+len(self.p)
        tri = np.concatenate([np.stack([k[:-1, :-1], k[:-1, 1:], k[1:, :-1]], 2).reshape(-1, 3), np.stack([k[:-1, 1:], k[1:, 1:], k[1:, :-1]], 2).reshape(-1, 3)])
        p, n = points.reshape(-1, 3), unit(normals.reshape(-1, 3))
        t = np.gradient(points, axis=1).reshape(-1, 3)
        self.p, self.n = np.concatenate((self.p, p)), np.concatenate((self.n, n))
        self.t = np.concatenate((self.t, unit(t-(t*n).sum(1, keepdims=True)*n)))
        self.r = np.concatenate((self.r, np.tile(uv, (len(p), 1))))
        self.fixed = np.concatenate((self.fixed, np.ones(len(p), bool)))
        g = np.cross(self.p[tri[:, 1]]-self.p[tri[:, 0]], self.p[tri[:, 2]]-self.p[tri[:, 0]])
        tri = tri[np.linalg.norm(g, axis=1) > 1.e-6]
        g = np.cross(self.p[tri[:, 1]]-self.p[tri[:, 0]], self.p[tri[:, 2]]-self.p[tri[:, 0]])
        wrong = (g*self.n[tri].mean(1)).sum(1) > 0                   # the engine takes the other hand
        tri[wrong] = tri[wrong][:, [0, 2, 1]]
        for lod in lods:
            self.f[lod] = np.concatenate((self.f[lod], tri))


class Car:
    def __init__(self, path):
        raw = zlib.decompress(Path(path).read_bytes()[12:])
        pictures, finishes, parts = struct.unpack_from('<III', raw, 384)
        at = 396
        for _ in range(pictures):
            _, w, h = struct.unpack_from('<III', raw, at)
            at += 12+3*w*h
        at += 44*finishes
        self.head, self.pivots, self.parts = raw[:at], [], []
        spare = np.unpackbits(np.frombuffer(zlib.decompress(base64.b85decode(SPARE)), np.uint8)).astype(bool)
        self.spare = first = 0
        for _ in range(parts):
            *pivot, sections = struct.unpack_from('<3fI', raw, at)
            at += 16
            mine = {}
            for _ in range(sections):
                finish, count, *use = struct.unpack_from('<II3I', raw, at)
                at += 20
                v = np.frombuffer(raw, '<f4', count*12, at).reshape(-1, 12).astype(float)
                at += count*48
                lods = []
                for n in use:
                    lods.append(np.frombuffer(raw, '<u2', n, at).reshape(-1, 3))
                    at += 2*n
                drop = spare[first:first+len(lods[0])]
                first += len(lods[0])
                self.spare += drop.sum()
                lods[0] = lods[0][~drop]
                mine[finish] = Sheet(v, lods, np.array(pivot))
            self.pivots.append(np.array(pivot))
            self.parts.append(mine)

    def write(self, path, check=False):
        raw, total, points = bytearray(self.head), np.zeros(3, int), 0
        for pivot, mine in zip(self.pivots, self.parts):
            raw += struct.pack('<3fI', *pivot, len(mine))
            for finish, s in sorted(mine.items()):
                used, back = np.unique(np.concatenate([f.ravel() for f in s.f]), return_inverse=True)
                n = unit(s.n[used])
                t = unit(s.t[used]-(s.t[used]*n).sum(1, keepdims=True)*n)
                v = np.column_stack(((s.p[used]-pivot)*TURN, n*TURN, t*TURN, s.r[used])).astype('<f4')
                v, same = np.unique(v, axis=0, return_inverse=True)
                back = same.ravel()[back.ravel()]
                if len(v) > 65535 or not np.isfinite(v).all():
                    raise ValueError((finish, len(v)))
                use = [3*len(f) for f in s.f]
                raw += struct.pack('<II3I', finish, len(v), *use)+v.tobytes()+back.ravel().astype('<u2').tobytes()
                total += np.array(use)//3
                points += len(v)
        data = struct.pack('<4sII', b'PHV1', len(raw), zlib.crc32(raw))+zlib.compress(raw, 9)
        if check and Path(path).read_bytes() != data:
            raise SystemExit('Another file')
        if not check:
            Path(path).write_bytes(data)
        print('faces', *total, 'points', points, 'faces nobody sees, taken out', self.spare)


def rim(sheets):
    """Edges with one face, of several finishes taken together: pairs of points."""
    p = np.concatenate([s.p for s in sheets])
    first = np.cumsum([0]+[len(s.p) for s in sheets])
    f = np.concatenate([s.f[0]+o for s, o in zip(sheets, first)])
    points, back = np.unique(np.round(p, 3), axis=0, return_inverse=True)
    f = back.ravel()[f]
    e = np.sort(f[:, [[0, 1], [1, 2], [2, 0]]].reshape(-1, 2), axis=1)
    e = e[e[:, 0] != e[:, 1]]
    e, n = np.unique(e, axis=0, return_counts=True)
    return points[e[n == 1]]


def beside(p, lines, reach):
    """How far points of a plane are from the nearest of many short lines, up to reach."""
    out = np.full(len(p), float(reach))
    a, d = lines[:, 0], lines[:, 1]-lines[:, 0]
    size = np.maximum((d*d).sum(1), 1.e-12)
    lo, hi = lines.min((0, 1))-reach, lines.max((0, 1))+reach
    near = np.flatnonzero(((p > lo) & (p < hi)).all(1))
    for i in range(0, len(near), 4096):
        q = p[near[i:i+4096], None]-a
        u = np.clip((q*d).sum(2)/size, 0., 1.)
        out[near[i:i+4096]] = np.minimum(np.sqrt(((q-u[..., None]*d)**2).sum(2).min(1)), reach)
    return out


def region(q, corners, round=0.):
    """How far points of a plane are outside of a shape with straight sides and round corners; less than nothing inside."""
    c = np.asarray(corners, float)
    lines = np.stack((c, np.roll(c, -1, 0)), 1)
    a, b = lines[:, 0], lines[:, 1]
    x, y = q[:, :1], q[:, 1:]
    with np.errstate(divide='ignore', invalid='ignore'):
        odd = (((a[:, 1] > y) != (b[:, 1] > y)) & (x < (b[:, 0]-a[:, 0])*(y-a[:, 1])/(b[:, 1]-a[:, 1])+a[:, 0])).sum(1) % 2
    return beside(q, lines, 60.)*np.where(odd, -1., 1.)-round


def reach(tris, q, axis):
    """The outermost skin over places of the plane across an axis, seen from its far end."""
    other = [i for i in range(3) if i != axis]
    a, b, c = (tris[:, i][:, other] for i in range(3))
    area = (b[:, 0]-a[:, 0])*(c[:, 1]-a[:, 1])-(c[:, 0]-a[:, 0])*(b[:, 1]-a[:, 1])
    ok = abs(area) > 1.e-9
    a, b, c, area, h = a[ok], b[ok], c[ok], area[ok], tris[ok][:, :, axis]
    out = []
    for x, y in q:
        u = ((x-a[:, 0])*(c[:, 1]-a[:, 1])-(c[:, 0]-a[:, 0])*(y-a[:, 1]))/area
        v = ((b[:, 0]-a[:, 0])*(y-a[:, 1])-(x-a[:, 0])*(b[:, 1]-a[:, 1]))/area
        on = (u >= -1.e-6) & (v >= -1.e-6) & (u+v <= 1+1.e-6)
        out.append(max((1-u-v)[on]*h[on, 0]+u[on]*h[on, 1]+v[on]*h[on, 2], default=np.nan))
    return np.array(out)


# ---------------------------------------------------------------- the lines of the car: height over the length

SHOULDER = ([-208, -190, -170, -150, -130, -113, -97, -60, -20, 20, 60, 95], [102, 104.6, 105, 103.4, 100, 95.5, 91, 87.2, 84.6, 82.6, 80.8, 79])
HOLLOW = ([-97, -80, -50, 0, 45, 60, 74, 88], [6.6, 5.6, 4., 3.3, 2.3, 1., 0., 0.])
CREST = ([84, 108, 132, 156, 180, 196], [3.8, -1.5, -4.7, -5.7, -4., -1.])        # of the front wing: height less distance from the middle
NOSE = ((54, 34.5), (61, 46), (85, 52), (87.5, 34.5))        # the opening at each corner of the nose, seen from ahead, less its corners of 3 cm
LID = ((60, 80), (112, 78), (132, 75), (154, 68.5), (174, 58), (188, 42), (195, 23), (197, 0), (195, -23), (188, -42), (174, -58), (154, -68.5), (132, -75), (112, -78), (60, -80))



def rounded(corners, steps=16):
    """The same outline without corners: Catmull and Rom, through every one of them."""
    p = np.asarray(corners, float)
    q = np.vstack((2*p[0]-p[1], p, 2*p[-1]-p[-2]))
    u = np.arange(steps)[:, None]/steps
    out = [((2*b)+(c-a)*u+(2*a-5*b+4*c-d)*u**2+(3*b-a-3*c+d)*u**3)/2 for a, b, c, d in zip(q, q[1:], q[2:], q[3:])]
    return np.vstack(out+[p[-1:]])


CURVE = rounded(LID)


class Form:
    """Where a point of the car goes, by the part and the finish it belongs to."""
    def __init__(self, car):
        body, doors = car.parts[0], car.parts[1:3]
        skin = rim([body[GLOSS], body[PAINT]])
        self.arches = []
        for x, z in WHEELS:
            r = np.hypot(skin[..., 0]-x, skin[..., 2]-z)
            e = skin[(r < 57).all(1) & (r > 43).all(1) & (abs(skin[..., 1]) > 97).all(1) & (skin[..., 2] > 15).all(1)]
            self.arches.append([e[(e[:, 0, 1]*s) > 0] for s in (-1, 1)])
        # The outline of each door, without the border between paint and dark sill that runs across it.
        self.seams, border = [], []
        for d in doors:
            dark, light = rim([d[GLOSS]]), rim([d[PAINT]])
            for e, other in ((light, dark), (dark, light)):
                far = beside(e.mean(1)[:, [0, 2]], other[..., [0, 2]], 9.) > .3
                self.seams.append(e[far & (abs(e[..., 1]) > 95).all(1) & (e[..., 2] < 99).all(1)])
                border.append(e[~far & (e[..., 2] < 57).all(1) & (e[..., 0] > -97.2).all(1)])
        self.seams = [np.concatenate(self.seams[:2]), np.concatenate(self.seams[2:])]
        dark = rim([body[GLOSS]])
        light = rim([body[PAINT]])
        light = light[(abs(light[..., 1]) > 99).all(1) & (light[..., 0] < -88).all(1) & (light[..., 0] > -123).all(1) & (light[..., 2] < 93).all(1) & (light[..., 2] > 55).all(1)]
        far = beside(light.mean(1)[:, [0, 2]], dark[(abs(dark[..., 1]) > 99).all(1)][..., [0, 2]], 9.) > .3
        border.append(light[~far & (light[..., 0] < -97.9).all(1)])
        self.sill = self.outline(np.concatenate(border).reshape(-1, 3)[:, [0, 2]])
        self.edge = light[far & (light[..., 0] > -98.4).all(1) & (light[..., 2] > 56.2).all(1)]      # of the body, along the rear edge of the doors
        self.back = self.outline(self.edge.reshape(-1, 3)[:, [2, 0]])

    @staticmethod
    def outline(q):
        """Mean value over a key, as two lists to look up in."""
        key, back = np.unique(np.round(q[:, 0]), return_inverse=True)
        return key, np.bincount(back.ravel(), q[:, 1])/np.bincount(back.ravel())

    def shoulder(self, p):
        return p[:, 2]-spline(p[:, 0], *SHOULDER)

    def border(self, p):
        """Over the upper edge of the dark sill."""
        return p[:, 2]-np.interp(p[:, 0], *self.sill)

    def crest(self, p):
        return (p[:, 2]-abs(p[:, 1])-spline(p[:, 0], *CREST))*.7071

    def mouth(self, p):
        """Ahead of the rear edge of the scoop behind a door."""
        z = np.clip((p[:, 2]-57.)/34., 0., 1.)
        return p[:, 0]-np.interp(p[:, 2], *self.back)+10.5*np.sin(z*np.pi)**.6

    def nose(self, p):
        return region(np.column_stack((abs(p[:, 1]), p[:, 2])), NOSE, 3.)

    def lid(self, p):
        return region(p[:, :2], CURVE)

    def seam(self, p):
        q, out = p[:, [0, 2]], np.full(len(p), 9.)
        for s, e in zip((-1, 1), self.seams):
            on = p[:, 1]*s > 0
            out[on] = beside(q[on], e[..., [0, 2]], 9.)
        return out

    def arch(self, p):
        q, out = p[:, [0, 2]], np.full(len(p), 9.)
        for both in self.arches:
            for s, e in zip((-1, 1), both):
                on = p[:, 1]*s > 0
                out[on] = np.minimum(out[on], beside(q[on], e[..., [0, 2]], 9.))
        return out

    def out(self, p, part, finish, far):
        """Centimetres to the outside at the skin."""
        x, z = p[:, 0], p[:, 2]
        t, low = self.shoulder(p), self.border(p)
        skin = finish in (GLOSS, PAINT)
        if finish == PAINT:
            low = np.where(low > -.5, np.maximum(low, 0.), low)       # further down it is the flange under the sill
        elif finish == GLOSS:
            low = np.minimum(low, -1.e-9)
        along = ramp(88., 58., x)*ramp(-207., -188., x)
        ridge = (.28+.57*ramp(-97., -120., x)+.35*ramp(-110., -140., x))*along       # beside the doors people get in: no wider there
        hollow = spline(x, *HOLLOW)
        over = np.clip(1.-t/6., 0., 1.)**2*ridge-.45*ramp(0., 6., t)*ramp(13., 7., t)*ramp(-104., -135., x)*along
        def under(size):
            return np.sin(np.clip(-t/size, 0., 1.)*np.pi/2)
        rise = np.clip(1.-low/np.maximum(low-t-11., 8.), 0., 1.)**2       # 0 at the bottom of the hollow, 1 at the sill
        d = ridge+under(11.)*(-(ridge+hollow)+rise*hollow)
        if part == 0:                                                  # the wing stands proud of the door and ends in a scoop
            m = self.mouth(p)
            proud = ridge*(1.-under(7.))+1.1*ramp(-11., 0., m)*ramp(57., 70., z)*ramp(87., 75., z)
            d = np.where(x < -60, proud+(d-proud)*ramp(0., 1.9, m), d)
        d = np.where(t > 0, over, d)
        # The dark sill lies deeper than the paint above it.
        step = np.where(low < 0, -2.*(1. if far and finish == GLOSS else ramp(0., -1., low))*ramp(-20., -7., low)*ramp(66., 50., x)*ramp(-112., -98., x)*ramp(18., 25., z), 0.)
        d = np.where(low < 0, step, d)
        a = self.arch(p)
        if skin:
            lip = np.where(x > 0, .28+.72*ramp(100., 124., x), 1.)      # beside the doors a leg passes
            d = d*ramp(1.5, 7., a)+lip*(.7*ramp(6., 0., a) if finish == GLOSS else np.where(a < .5, 1.-.3*(1.-a/.5)**2, ramp(3.3, 2.5, a)))
        else:                                                          # what is under the skin stays clear of the tyre
            d = d*ramp(1.5, 7., a)
        g = self.seam(p)
        if part:                                                       # a door is thin along its edges, and its inner side stays where the cabin and he who gets in know it
            if not skin:
                return np.zeros_like(d)
            d = np.maximum(d, -2.4*np.maximum(g-1., 0.))
        if not skin:                                                   # large faces under the skin stay clear of it where it moves
            return d-ramp(3., 9., a)*(.6*ramp(.05, .5, abs(d))+(0. if far else .9*ramp(5., 1.5, g)*ramp(97., 92., z)*ramp(24., 32., z)))
        return d if far or part else d-np.where(g < .9, .9*(1.-g/.9)**2, 0.)*ramp(97., 92., z)*ramp(24., 32., z)

    def __call__(self, p, part, finish, far=False):
        s, side = abs(p[:, 1]), np.sign(p[:, 1])
        d = np.zeros_like(p)
        on = np.flatnonzero((s > 84) & (p[:, 2] > 15) & (p[:, 2] < 116) & (p[:, 0] < 192) & (p[:, 0] > -209))
        d[on, 1] = self.out(p[on], part, finish, far)*ramp(84., 99., s[on])*side[on]*np.where(s[on] > 106.3, 0., 1.)
        if part:
            return d
        # The opening in the corner of the nose, with a thick rim. What lies behind gives way.
        on = np.flatnonzero((p[:, 0] > 180) & (s > 46) & (s < 98) & (p[:, 2] > 26) & (p[:, 2] < 61))
        g = self.nose(p[on])
        deep = np.where(g > 0, .7*ramp(3., .8, g), .7-7.7*ramp(0., -2., g))*ramp(182., 196., p[on, 0])*ramp(-98., -94., -s[on])
        d[on, 0] += deep*.91
        d[on, 1] += deep*.41*ramp(66., 86., s[on])*side[on]
        if finish not in (GLOSS, PAINT):
            return d
        # A sharp crest over the front wheel.
        on = np.flatnonzero((p[:, 0] > 82) & (p[:, 0] < 190) & (s > 74) & (p[:, 2] > 72))
        t = self.crest(p[on])
        up = 1.15*np.clip(1.-abs(t)/7., 0., 1.)**2*ramp(83., 100., p[on, 0])*ramp(189., 172., p[on, 0])*.7071
        d[on, 1] += up*side[on]
        d[on, 2] += up
        if far:
            return d
        # Shut lines: the lid in front, the lid and the bumper behind.
        on = np.flatnonzero((p[:, 0] > 100) & (p[:, 2] > 62) & (s < 72))
        g = abs(self.lid(p[on]))
        d[on, 2] -= .9*np.clip((.235-g)/.13, 0., 1.)*ramp(101., 104., p[on, 0])
        on = np.flatnonzero((p[:, 0] < -184) & (s > 60) & (p[:, 2] > 60))
        q, w = p[on], s[on]
        back = .9*np.maximum(np.clip((.235-abs(w-66.))/.13, 0., 1.)*ramp(90.2, 90.5, q[:, 2]), np.clip((.235-abs(q[:, 2]-70.))/.13, 0., 1.)*ramp(65.5, 67.5, w))*ramp(-184., -188., q[:, 0])
        face = ramp(98., 90., w)
        d[on, 0] += back*face*.8
        d[on, 1] -= back*(1.-face)*side[on]
        d[on, 2] -= back*face*.6*ramp(80., 100., q[:, 2])
        return d

    def cells(self, p):
        """On which side of the sharp line."""
        return (self.shoulder(p) > 0)*1+(self.crest(p) > 0)*2

    def on(self, p):
        return (abs(self.shoulder(p)) < 2.e-3)*1+(abs(self.crest(p)) < 2.e-3)*2


def cut(value, level, inside, least=0.):
    """An edge along value = level, for edges whose two ends are inside."""
    def where(a, b):
        out = np.full(len(a), np.nan)
        k = np.flatnonzero(inside(a) & inside(b) & (np.linalg.norm(a-b, axis=1) >= least))
        if not len(k):
            return out
        a, b = a[k], b[k]
        x, y = value(a)-level, value(b)-level
        hit = (x*y < 0) & (abs(x) > 1.e-3) & (abs(y) > 1.e-3)
        k, a, b, x = k[hit], a[hit], b[hit], x[hit]
        lo, hi = np.zeros(len(k)), np.ones(len(k))
        for _ in range(26):
            m = (lo+hi)/2
            same = (value(a+(b-a)*m[:, None])-level)*x > 0
            lo, hi = np.where(same, m, lo), np.where(same, hi, m)
        m = (lo+hi)/2
        out[k] = np.where((m > .002) & (m < .998), m, np.nan)
        return out
    return where


def halves(size, inside):
    """The middle of every edge longer than that."""
    def where(a, b):
        return np.where((np.linalg.norm(a-b, axis=1) > size) & inside((a+b)/2), .5, np.nan)
    return where


def shape(sheet, form, *kind):
    """Move the points, turn the normals. Points on a sharp line get one normal for each side."""
    corner, face = np.concatenate([f.ravel() for f in sheet.f]), np.concatenate([np.repeat(np.arange(len(f)), 3)+o for f, o in zip(sheet.f, np.cumsum([0]+[len(f) for f in sheet.f]))])
    f = np.concatenate(sheet.f)
    mid = sheet.p[f].mean(1)
    line = np.where(sheet.fixed, 0, form.on(sheet.p))
    key, back = np.unique(corner*4+(form.cells(mid)[face] & line[corner]), return_inverse=True)
    old = key//4
    p, n, t = sheet.p[old], sheet.n[old], sheet.t[old]
    to = np.zeros_like(p)
    np.add.at(to, back.ravel(), mid[face]-sheet.p[corner])
    q = p+np.where(line[old] > 0, .09, 0.)[:, None]*unit(to)
    h = .012
    j = np.stack([(form(q+d, *kind)-form(q-d, *kind))/(2*h) for d in np.eye(3)*h], axis=2)+np.eye(3)       # j[i, a, b]: d a / d b
    moved = p+form(p, *kind)
    stay = sheet.fixed[old] | (abs(j-np.eye(3)).max((1, 2)) < 1.e-9)
    new = np.linalg.solve(np.swapaxes(j, 1, 2), n[..., None])[..., 0]
    if (np.linalg.det(j) < .1).any():
        raise ValueError(('The skin folds over', kind, np.round(sheet.p[old][np.linalg.det(j) < .1][:5], 1)))
    sheet.p = np.where(sheet.fixed[old][:, None], p, moved)
    sheet.n = np.where(stay[:, None], n, unit(new))
    sheet.t = np.where(stay[:, None], t, unit((j @ t[..., None])[..., 0]))
    sheet.r, sheet.fixed = sheet.r[old], sheet.fixed[old]
    ends = np.cumsum([0]+[f.size for f in sheet.f])
    sheet.f = [back.ravel()[a:b].reshape(-1, 3) for a, b in zip(ends, ends[1:])]
    relax(sheet, p, n)


def relax(sheet, old, normals):
    """A face that is larger than what it has to follow can end up looking the other way than the normals of its points.
    Those points then go where the points around them go, but for the ones on a border."""
    at, one = np.unique(old, axis=0, return_inverse=True)
    one = one.ravel()
    f = np.concatenate(sheet.f)
    w = one[f]
    fixed = np.zeros(len(at), bool)
    fixed[one[sheet.fixed]] = True
    edges = []
    for g in sheet.f:
        e, n = np.unique(np.sort(one[g][:, [[0, 1], [1, 2], [2, 0]]].reshape(-1, 2), 1), axis=0, return_counts=True)
        fixed[e[n == 1]] = True
        edges.append(e)
    a, b = np.unique(np.concatenate(edges), axis=0).T
    go = np.zeros_like(at)
    go[one] = sheet.p-old
    def face(q):
        return np.cross(q[w[:, 1]]-q[w[:, 0]], q[w[:, 2]]-q[w[:, 0]])
    odd = (face(at)*normals[f].sum(1)).sum(1) >= 0                      # the engine takes the other hand
    want, done = sheet.n[f].sum(1), np.zeros(len(at), bool)
    for _ in range(60):
        now = face(at+go)
        bad = np.zeros(len(at), bool)
        bad[w[((now*want).sum(1) > 0) & ~odd & (np.linalg.norm(now, axis=1) > .02)]] = True
        bad &= ~fixed
        if not bad.any():
            break
        total, many = np.zeros_like(go), np.zeros(len(go))
        for i, j in ((a, b), (b, a)):
            np.add.at(total, i, go[j])
            np.add.at(many, i, 1)
        go[bad] = total[bad]/many[bad][:, None]
        done |= bad
    n = np.zeros_like(sheet.n)
    for k in range(3):
        np.add.at(n, f[:, k], -face(at+go))
    again = done[one] & (np.linalg.norm(n, axis=1) > 1.e-6)
    sheet.p[again] = (at+go)[one[again]]
    sheet.n[again] = unit(n[again])


def build(path):
    car = Car(path)
    form = Form(car)
    def flank(p):
        s = abs(p[:, 1])
        return (s > 93) & (s < 106.3) & (p[:, 2] > 15) & (p[:, 2] < 112) & (p[:, 0] < 94) & (p[:, 0] > -209)
    def around(p):
        return (abs(p[:, 1]) > 95) & (p[:, 2] > 16)
    def door(p):
        return (abs(p[:, 1]) > 93) & (p[:, 2] < 99)
    def hollow(p):
        return flank(p) & (form.shoulder(p) < 12.) & (p[:, 0] > -125)
    def corner(p):
        return (p[:, 0] > 176) & (abs(p[:, 1]) > 44) & (abs(p[:, 1]) < 99) & (p[:, 2] > 25) & (p[:, 2] < 62)
    def front(p):
        return (p[:, 0] > 150) & (abs(p[:, 1]) > 30) & (p[:, 2] > 18) & (p[:, 2] < 75)
    def wing(p):
        return (p[:, 0] > 82) & (p[:, 0] < 191) & (abs(p[:, 1]) > 74) & (p[:, 2] > 70)
    def scoop(p):
        return (p[:, 0] < -86) & (p[:, 0] > -118) & (abs(p[:, 1]) > 96) & (p[:, 2] > 56) & (p[:, 2] < 92)
    def wide(p):
        return (p[:, 0] < -80) & (p[:, 0] > -122) & (abs(p[:, 1]) > 94) & (p[:, 2] > 56) & (p[:, 2] < 97)
    def bonnet(p):
        return (p[:, 0] > 101) & (p[:, 2] > 60) & (abs(p[:, 1]) < 84)
    def tail(p):
        return (p[:, 0] < -183) & (abs(p[:, 1]) > 55) & (p[:, 2] > 60)
    tris = np.concatenate([s.p[s.f[0]] for s in (car.parts[0][GLOSS], car.parts[0][PAINT], car.parts[0][TRIM])])
    edges = rim([car.parts[0][GLOSS], car.parts[0][PAINT]])
    for k in range(3):
        for finish in (GLOSS, PAINT):
            s = car.parts[k][finish]
            def lines(lod, value, levels, inside, least=0.):           # least: edges shorter than this are fine enough for a slope
                for level in levels:
                    s.split(lod, cut(value, level, inside, least))
            if finish == PAINT:
                lines(0, form.shoulder, (0.,), hollow)
                lines(0, form.shoulder, (-4., -11.), hollow, 4.)
                lines(0, form.shoulder, (0.,), flank)
            else:
                lines(0, form.border, (-1.,), lambda p: flank(p) & (p[:, 0] < 70) & (p[:, 0] > -122))
            if finish == PAINT:
                lines(0, form.seam, (.9,), door)
            if k or finish == GLOSS:
                continue
            lines(0, form.arch, (3.3, 2.5), around)
            lines(0, form.nose, (.8,), corner, 1.5)
            lines(0, form.nose, (0., -1.2, -2.), corner)
            lines(2, form.nose, (-1.,), front)
            lines(0, form.mouth, (-4.,), wide, 2.)
            lines(0, form.mouth, (0., .6, 1.2, 1.9), wide)
            lines(2, form.mouth, (1.,), scoop)
            lines(0, form.crest, (0.,), wing)
            for size in (6., 3.):                                      # small faces first, so the line is round
                s.split(0, halves(size, lambda p: bonnet(p) & (abs(form.lid(p)) < 3.)))
            # Through the sharpest bend first: a large face takes the short way inside of it.
            lines(0, lambda p: p[:, 0]-LID[4][0], (0.,), lambda p: bonnet(p) & (abs(form.lid(p)) < 4.))
            lines(0, form.lid, (.25, .1, -.1, -.25), bonnet)
            lines(0, lambda p: abs(p[:, 1])-66., (.25, .1, -.1, -.25), lambda p: tail(p) & (p[:, 2] > 90))
            lines(0, lambda p: p[:, 2]-70., (.25, .1, -.1, -.25), tail)
    # What is inside of the openings and of a shut line is dark.
    paint, trim, away = car.parts[0][PAINT], car.parts[0][TRIM], []
    for lod, f in enumerate(paint.f):
        c = paint.p[f].mean(1)
        s = abs(c[:, 1])
        slit = (bonnet(c) & (abs(form.lid(c)) < .245) & (c[:, 0] > 104)) | (tail(c) & (c[:, 0] < -187) & ((abs(s-66.) < .245) & (c[:, 2] > 90.5) | (abs(c[:, 2]-70.) < .245) & (s > 67)))
        away.append(slit & (lod == 0) | (front(c) & (form.nose(c) < -1.1)) | (scoop(c) & (form.mouth(c) > 1.2) & (c[:, 0] < np.interp(c[:, 2], *form.back)+.4)))
    for k in range(3):
        for finish, s in car.parts[k].items():
            if finish in (GLASS, 13, 14):
                continue
            # No grooves further off: the faces there are larger than those.
            far = Sheet.__new__(Sheet)
            far.__dict__ = {**s.__dict__, 'f': [s.f[0][:0], s.f[1], s.f[2]]}
            s.f = [s.f[0], s.f[0][:0], s.f[0][:0]]
            shape(far, form, k, finish, True)
            shape(s, form, k, finish)
            s.take(far)
    dark = Sheet.__new__(Sheet)
    dark.__dict__ = {**paint.__dict__, 'f': [f[a] for f, a in zip(paint.f, away)]}
    paint.f = [f[~a] for f, a in zip(paint.f, away)]
    trim.take(dark)
    returns(car, form, edges)
    blades(car, form, tris)
    # The game reads no more than 220,000 faces with the tail, 6,708 of them its own. Some three thousand stay free.
    left = sum(len(s.f[0]) for part in car.parts for s in part.values())-ROOM[0]
    for finish in (TRIM, GLOSS):
        left -= thin(car.parts[0], finish, left)
    if left > 1:
        raise ValueError(('Too many faces', left))
    street(car)
    lining(car)
    return car


HIDE = 3
# Where one looks first: boxes of the car, x from and to, how far from the middle, height, and how much more they count from across the street.
LOOK = ((-240, -190, 0, 98, 8, 54, 11.), (-240, -180, 0, 95, 80, 118, 1.5), (-130, -90, 86, 112, 53, 97, 10.), (183, 242, 43, 97, 58, 82, 12.),
        (176, 242, 0, 100, 13, 62, 9.5))
DOOR = 2250                                                             # faces of a door
WIPERS = 115, 155, 0, 62, 88, 120                                       # a quarter of the trim is in them, and all of it finer than a pixel


def street(car):
    """The second form of the body and the doors, made anew from the first. The one the file comes with has every fourth face of everything;
    a pixel is 1.5 cm wide where it begins, and one sees neither the floor nor the back of a seat from there."""
    cloud = np.concatenate([s.p[s.f[0]] for part in car.parts for finish, s in part.items() if finish != GLASS])
    finishes = TRIM, GLOSS, PAINT, HIDE
    rest = sum(len(s.f[1]) for k, part in enumerate(car.parts) for finish, s in part.items() if k > 2 or finish not in finishes)
    for k in (1, 2, 0):
        sheets = [car.parts[k][finish] for finish in finishes]
        first = np.cumsum([0]+[len(s.p) for s in sheets])
        p, n = np.concatenate([s.p for s in sheets]), np.concatenate([s.n for s in sheets])
        f = np.concatenate([s.f[0]+at for s, at in zip(sheets, first)])
        kind = np.repeat(finishes, [len(s.f[0]) for s in sheets])
        c = p[f].mean(1)
        def box(x, x1, y, y1, z, z1):
            s = abs(c[:, 1])
            return (c[:, 0] > x) & (c[:, 0] < x1) & (s >= y) & (s < y1) & (c[:, 2] > z) & (c[:, 2] < z1)
        weight = .004+.996*np.minimum(1., 2.5*seen(cloud, c, np.linalg.norm(p[f]-c[:, None], axis=2).max(1)))
        for *where, more in LOOK:
            weight[box(*where)] *= more
        if k == 0:
            weight[box(*WIPERS) & (kind == TRIM)] *= .06
        for x, z in WHEELS:                                             # a chord across an arch would come down to the tyre
            r = np.hypot(c[:, 0]-x, c[:, 2]-z)
            weight[(r > 47) & (r < 58) & (abs(c[:, 1]) > 90) & (c[:, 2] > 60)] = 12.
        f, kind = fewer(f, p, n, kind, weight, DOOR if k else ROOM[1]-rest)
        for finish, s, at in zip(finishes, sheets, first):
            s.f[1] = f[kind == finish]-at
        rest += len(f) if k else 0
        print('form 1 part', k, 'faces', len(f))


def seen(cloud, places, sizes, step=2.):
    """How much of each face one sees from around the car, 0 to 1. cloud: all faces that hide something. places: middles of the faces asked about."""
    lo = np.zeros(len(places))
    a, b, c = cloud[:, 0], cloud[:, 1], cloud[:, 2]
    long = np.maximum(np.linalg.norm(b-a, axis=1), np.maximum(np.linalg.norm(c-b, axis=1), np.linalg.norm(a-c, axis=1)))
    dots = [cloud.mean(1)]
    for most, n in ((3., 2), (8., 5), (25., 14), (1.e9, 40)):
        t = cloud[(long > {2: 1.2, 5: 3., 14: 8., 40: 25.}[n]) & (long <= most)]
        i, j = np.meshgrid(np.arange(n+1), np.arange(n+1))
        k = (i+j) <= n
        w = np.column_stack((i[k], j[k], n-i[k]-j[k]))/n
        dots.append(np.einsum('kc,tcd->tkd', w, t).reshape(-1, 3))
    dots = np.concatenate(dots)
    count = 0
    for up in (2., 9., 22., 45.):
        for turn in range(0, 360, 20):
            e, z = np.radians(up), np.radians(turn+up)
            look = np.array([np.cos(e)*np.cos(z), np.cos(e)*np.sin(z), np.sin(e)])
            right = np.array([-np.sin(z), np.cos(z), 0.])
            top = np.cross(look, right)
            def cell(p):
                u, v = np.floor((p@right+400)/step).astype(int), np.floor((p@top+400)/step).astype(int)
                return u*500+v
            deep = np.full(500*500, -1.e9)
            np.maximum.at(deep, cell(dots), dots@look)
            lo += places@look > deep[cell(places)]-1.5-.5*np.minimum(sizes, 6.)
            count += 1
    return lo/count


def fewer(faces, pos, nor, group, weight, target, far=.12, tilt=.04, rim=6., tiny=.8, speck=1.):
    """Take points out of a mesh until target faces are left. faces: corners as rows of pos and nor. group: which finish a face is.
    A point goes to a neighbour, with all its corners at once, so finishes do not part from each other."""
    _, first, at = np.unique(np.round(pos, 3), axis=0, return_index=True, return_inverse=True)
    at = at.ravel()
    P = pos[first]
    tri = [tuple(t) for t in at[faces].tolist()]
    cor = [tuple(t) for t in faces.tolist()]
    ok = [len(set(t)) == 3 for t in tri]
    p = [tuple(x) for x in P.tolist()]
    nn = [tuple(x) for x in nor.tolist()]
    # Specks that hang on nothing go first.
    up = np.arange(len(p))
    f = at[faces]
    while True:
        low = np.minimum.reduce([up[f[:, 0]], up[f[:, 1]], up[f[:, 2]]])
        new = up.copy()
        for k in range(3):
            np.minimum.at(new, f[:, k], low)
        new = new[new]
        if (new == up).all():
            break
        up = new
    most, least = np.full((len(p), 3), -1.e9), np.full((len(p), 3), 1.e9)
    np.maximum.at(most, up, P)
    np.minimum.at(least, up, P)
    bare = (np.linalg.norm(most-least, axis=1) < speck)[up[f[:, 0]]]
    ok = [a and not b for a, b in zip(ok, bare)]
    ring = [set() for _ in p]
    for i, t in enumerate(tri):
        if ok[i]:
            for v in t:
                ring[v].add(i)
    # Planes of the faces, and of the borders between finishes, an own plane across them.
    A, B, C = P[at[faces[:, 0]]], P[at[faces[:, 1]]], P[at[faces[:, 2]]]
    g = np.cross(B-A, C-A)
    size = np.linalg.norm(g, axis=1)
    g /= np.maximum(size, 1.e-12)[:, None]
    Q = np.zeros((len(p), 10))
    def plane(v, n, q, w):
        d = -(n*q).sum(1)
        a, b, c = n.T
        np.add.at(Q, v, np.column_stack((a*a, a*b, a*c, a*d, b*b, b*c, b*d, c*c, c*d, d*d))*w[:, None])
    area = size/2*weight
    for k in range(3):
        plane(at[faces[:, k]], g, A, area/far**2)
    e = np.sort(np.concatenate([at[faces[:, [k, (k+1) % 3]]] for k in range(3)]), axis=1)
    who = np.tile(np.arange(len(faces)), 3)
    key = e[:, 0]*len(p)+e[:, 1]
    order = np.lexsort((group[who], key))
    e, who, key = e[order], who[order], key[order]
    start = np.flatnonzero(np.r_[True, key[1:] != key[:-1]])
    many = np.diff(np.r_[start, len(key)])
    low = np.minimum.reduceat(group[who], start)
    high = np.maximum.reduceat(group[who], start)
    edge = np.zeros(len(key), bool)
    for s, m, x in zip(start, many, (many == 1) | (low != high)):
        edge[s:s+m] = x
    d = P[e[:, 1]]-P[e[:, 0]]
    length = np.linalg.norm(d, axis=1)
    across = np.cross(d, g[who])
    across /= np.maximum(np.linalg.norm(across, axis=1), 1.e-12)[:, None]
    for k in (0, 1):
        plane(e[edge, k], across[edge], P[e[edge, 0]], (rim*length*weight[who])[edge]/far**2)
    Q = Q.tolist()
    kind = np.zeros(len(pos), int)
    kind[faces.ravel()] = np.repeat(group, 3)
    kind = kind.tolist()
    own = [0.]*len(p)                                                   # area around a point, as far as it is seen
    for i, t in enumerate(tri):
        if ok[i]:
            for v in t:
                own[v] += float(area[i])/3
    def price(u, v):
        """What it costs to take u to v, and the corners that replace those of u; nothing when it cannot be done."""
        turn, stay = {}, []
        x, y, z = p[v]
        for i in ring[u]:
            t = tri[i]
            if v in t:
                a = cor[i][t.index(u)]
                b = cor[i][t.index(v)]
                if turn.setdefault(a, b) != b and nn[turn[a]] != nn[b]:
                    return None
            else:
                stay.append(i)
        ux, uy, uz = p[u]
        more = 0.
        for i in stay:                                                  # a corner no edge leads on from: the one most like it
            a = cor[i][tri[i].index(u)]
            if a not in turn:
                o = nn[a]
                there = [(sum((s-t)**2 for s, t in zip(nn[c], o)), c) for j in ring[v] for c in [cor[j][tri[j].index(v)]] if kind[c] == kind[a]]
                if not there:
                    return None
                far2, turn[a] = min(there)
                more += far2
        best, near, tip = 1.e9, None, None
        for i in stay:
            t, c = tri[i], cor[i]
            k = t.index(u)
            a = c[k]
            q, r = p[t[k-2]], p[t[k-1]]
            e1, e2, e3 = q[0]-ux, q[1]-uy, q[2]-uz
            f1, f2, f3 = r[0]-ux, r[1]-uy, r[2]-uz
            o1, o2, o3 = e2*f3-e3*f2, e3*f1-e1*f3, e1*f2-e2*f1
            e1, e2, e3 = q[0]-x, q[1]-y, q[2]-z
            f1, f2, f3 = r[0]-x, r[1]-y, r[2]-z
            m1, m2, m3 = e2*f3-e3*f2, e3*f1-e1*f3, e1*f2-e2*f1
            oo, mm = (o1*o1+o2*o2+o3*o3)**.5, (m1*m1+m2*m2+m3*m3)**.5
            if mm < 1.e-7:
                return None
            if mm < tiny and oo < tiny:                                 # a speck: nobody can tell how it lies
                continue
            if oo > 1.e-7 and o1*m1+o2*m2+o3*m3 < .5*oo*mm:
                return None
            for w in (turn[a], c[k-2], c[k-1]):                         # a face may not look away from its own light
                n = nn[w]
                if n[0]*m1+n[1]*m2+n[2]*m3 > -.15*mm:
                    if oo < 1.e-7 or n[0]*o1+n[1]*o2+n[2]*o3 <= -.15*oo:
                        return None
            # Where the point was: the light there afterwards.
            g1, g2, g3 = ux-x, uy-y, uz-z
            s = ((g2*f3-g3*f2)*m1+(g3*f1-g1*f3)*m2+(g1*f2-g2*f1)*m3)/mm/mm
            h = ((e2*g3-e3*g2)*m1+(e3*g1-e1*g3)*m2+(e1*g2-e2*g1)*m3)/mm/mm
            out = max(0., -s, -h, s+h-1.)
            s, h = max(0., s), max(0., h)
            if s+h > 1.:
                s, h = s/(s+h), h/(s+h)
            if out < best-1.e-9:
                best, near, tip = out, (turn[a], c[k-2], c[k-1], 1.-s-h, s, h), a
        q = Q[u]
        w = Q[v]
        a, b, c, d, e, f, g, h, j, k = [s+t for s, t in zip(q, w)]
        cost = max(0., a*x*x+2*b*x*y+2*c*x*z+2*d*x+e*y*y+2*f*y*z+2*g*y+h*z*z+2*j*z+k)
        cost += own[u]*more/len(stay)/tilt**2 if stay else 0.
        if near:
            i, j, k, a, b, c = near
            i, j, k, o = nn[i], nn[j], nn[k], nn[tip]
            n = [i[s]*a+j[s]*b+k[s]*c for s in range(3)]
            l = max(1.e-6, (n[0]**2+n[1]**2+n[2]**2)**.5)
            cost += own[u]*((n[0]/l-o[0])**2+(n[1]/l-o[1])**2+(n[2]/l-o[2])**2)/tilt**2
        l = (ux-x)**2+(uy-y)**2+(uz-z)**2
        return cost+1.e-7*l, turn
    def beside(u):
        return {v for i in ring[u] for v in tri[i]}-{u}
    stamp, heap = [0]*len(p), []
    def push(u):
        found = None
        for v in sorted(beside(u)):
            c = price(u, v)
            if c and (found is None or c[0] < found[0]):
                found = c[0], v
        if found:
            heapq.heappush(heap, (found[0], u, found[1], stamp[u]))
    for u in range(len(p)):
        push(u)
    left = sum(ok)
    while left > target and heap:
        c, u, v, s = heapq.heappop(heap)
        if s != stamp[u] or not ring[u]:
            continue
        now = price(u, v)
        if now is None:
            stamp[u] += 1
            push(u)
            continue
        ends = {w for i in ring[u] if v in tri[i] for w in tri[i]}-{u, v}
        if beside(u) & beside(v) != ends:                                # it would close a loop
            stamp[u] += 1
            found = None
            for w in sorted(beside(u)-{v}):
                k = price(u, w)
                if k and beside(u) & beside(w) == {x for i in ring[u] if w in tri[i] for x in tri[i]}-{u, w} and (found is None or k[0] < found[0]):
                    found = k[0], w
            if found:
                heapq.heappush(heap, (found[0], u, found[1], stamp[u]))
            continue
        touched = beside(u)
        for i in list(ring[u]):
            t = tri[i]
            if v in t:
                for w in t:
                    ring[w].discard(i)
                ok[i] = False
                left -= 1
            else:
                k = t.index(u)
                tri[i] = t[:k]+(v,)+t[k+1:]
                cor[i] = cor[i][:k]+(now[1][cor[i][k]],)+cor[i][k+1:]
                ring[v].add(i)
        ring[u] = set()
        Q[v] = [a+b for a, b in zip(Q[u], Q[v])]
        own[v] += own[u]
        for w in sorted(touched):
            stamp[w] += 1
            push(w)
    ok = np.array(ok)
    return np.array(cor)[ok], group[ok]


def thin(part, finish, many, lod=0, worst=.03, flat=.995, shade=.008):
    """Take up to that many faces out of one form of a finish: points go that lie in the middle of a flat place, the flattest first.
    What stays does not move. Points on a border, on an edge or on a seam of the picture stay, so there are no slits."""
    s = part[finish]
    f, p, n, r = s.f[lod], s.p, s.n, s.r
    where = {}
    for sheet in part.values():
        for q in np.unique(sheet.f[lod]):
            key = tuple(np.round(sheet.p[q], 3))
            where[key] = where.get(key, 0)+1
    faces = [tuple(map(int, t)) for t in f]
    alive, ring = [True]*len(faces), {}
    for i, t in enumerate(faces):
        for v in t:
            ring.setdefault(v, set()).add(i)

    def around(v):
        """The points next to it, or nothing when it lies on a border."""
        count = {}
        for i in ring[v]:
            for w in faces[i]:
                if w != v:
                    count[w] = count.get(w, 0)+1
        return count if len(count) > 2 and all(c == 2 for c in count.values()) else None

    def best(v):
        near = around(v)
        if near is None:
            return None
        mine = [faces[i] for i in ring[v]]
        old = np.array([np.cross(p[b]-p[a], p[c]-p[a]) for a, b, c in mine])
        size = np.linalg.norm(old, axis=1)
        if size.min() < 1.e-9:
            return None
        up = unit(old.sum(0))
        if ((old/size[:, None]) @ up).min() < flat:
            return None
        found = None
        dense = max(np.linalg.norm(r[w, 1:]-r[v, 1:])/max(np.linalg.norm(p[w]-p[v]), 1.e-6) for w in near)
        for u in sorted(near):
            if len(near.keys() & {w for i in ring[u] for w in faces[i]}-{u, v}) != 2:
                continue
            new = np.array([[u if w == v else w for w in t] for t in mine if u not in t])
            a, b, c = p[new[:, 0]], p[new[:, 1]], p[new[:, 2]]
            g = np.cross(b-a, c-a)
            area = np.linalg.norm(g, axis=1)
            longest = np.maximum(np.maximum(((b-a)**2).sum(1), ((c-b)**2).sum(1)), ((a-c)**2).sum(1))
            if (area < .045*longest).any() or ((g/area[:, None]) @ up).min() < flat:
                continue
            g = g/area[:, None]
            x = np.stack([(np.cross(e-d, p[v]-d)*g).sum(1) for d, e in ((b, c), (c, a), (a, b))], 1)/area[:, None]
            k = int(x.min(1).argmax())
            if x[k].min() < -.01:
                continue
            m = unit(x[k] @ n[new[k]])
            turn = np.degrees(np.arccos(np.clip(m @ n[v], -1., 1.)))
            slip = np.linalg.norm(x[k] @ r[new[k], 1:]-r[v, 1:])/max(dense, 1.e-9)
            cost = abs((p[v]-a[k]) @ g[k])+shade*turn+.1*slip
            if cost < worst and (found is None or cost < found[0]):
                found = float(cost), v, u
        return found

    loose = [v for v in sorted(ring) if where[tuple(np.round(p[v], 3))] == 1]
    mark, heap = dict.fromkeys(loose, 0), []
    for v in loose:
        b = best(v)
        if b:
            heapq.heappush(heap, (b[0], v, b[2], 0))
    gone, last = 0, 0.
    while heap and gone < many:
        cost, v, u, age = heapq.heappop(heap)
        if mark.get(v) != age or v not in ring:
            continue
        near = around(v)
        for i in list(ring[v]):
            t = faces[i]
            for w in t:
                ring[w].discard(i)
            if u in t:
                alive[i] = False
                gone += 1
            else:
                faces[i] = tuple(u if w == v else w for w in t)
                for w in faces[i]:
                    ring[w].add(i)
        del ring[v]
        last = max(last, cost)
        for w in near:
            if w in mark and w in ring:
                mark[w] += 1
                b = best(w)
                if b:
                    heapq.heappush(heap, (b[0], w, b[2], mark[w]))
    s.f[lod] = np.array([t for t, a in zip(faces, alive) if a], np.int64).reshape(-1, 3)
    print('form', lod, 'finish', finish, 'flat faces taken out', gone, 'worst', round(last, 4), 'cm')
    return gone


# From some way off the lining of the wheel arch came out through the dark panel ahead of the rear wheel: a pale spot on it from one form to the next.
# forms, places as they are in the file. At the edge of the arch, behind -118, it goes in less: more shows from behind.
LINING = 28, 1.5, .5, (
    ((1,), ((-120.8, -103.3, 56.8), (-119., -96.7, 32.8), (-99.1, -102.1, 55.2), (-97.2, -96.4, 32.1), (-79.6, -97.2, 30.9))),
    ((1, 2), ((-121.1, 104.3, 59.5), (-120.8, 103.3, 56.8), (-119., 96.7, 32.8), (-98.8, 103.8, 55.7), (-97.2, 96.4, 32.1), (-95.7, 102.6, 52.3), (-84., 98.1, 37.1))))
SHOULDERS = 6, 1, (-90., 99.), .8       # finish, form, ahead of and above what, cm outwards: the brown edges of the seats, a straight line there, lay behind the black beside them


def apart(s, lod, here, by):
    """Moves points of one form. The others share those there are, so it gets points of its own."""
    new = np.arange(len(s.p))
    new[here] = len(s.p)+np.arange(len(here))
    for name in ('p', 'n', 't', 'r', 'fixed'):
        setattr(s, name, np.concatenate((getattr(s, name), getattr(s, name)[here])))
    s.p[len(s.p)-len(here):] += by
    s.f[lod] = new[s.f[lod]]


def lining(car):
    finish, deep, edge, rows = LINING
    s = car.parts[0][finish]
    for lods, places in rows:
        for lod in lods:
            here = np.unique(s.f[lod])
            here = here[(np.linalg.norm(s.p[here][:, None]-np.array(places), axis=2) < .12).any(1)]
            if len(np.unique(np.round(s.p[here], 1), axis=0)) != len(places):
                raise ValueError(('The lining is not where it was', lod, len(here)))
            apart(s, lod, here, -np.sign(s.p[here])*[0., 1., 0.]*np.where(s.p[here, :1] < -118., edge, deep))
    finish, lod, low, out = SHOULDERS
    s = car.parts[0][finish]
    here = np.unique(s.f[lod])
    here = here[(s.p[here][:, [0, 2]] > low).all(1)]
    _, at = np.unique(np.round(s.p[here], 2), axis=0, return_inverse=True)
    way = np.zeros((at.max()+1, 3))
    np.add.at(way, at.ravel(), s.n[here])                               # one way for all that lie at one place: no slit opens
    apart(s, lod, here, out*unit(way*[1., 1., 0.])[at.ravel()])


def returns(car, form, edges):
    """What a rolled edge shows: paint around the arches."""
    e = edges[(abs(edges[..., 1]) > 97).all(1)].reshape(-1, 3)
    e = e[form.arch(e) < .02]
    e = e+form(e, 0, PAINT)
    for x, z in WHEELS:
        for side in (-1, 1):
            q = e[(e[:, 1]*side > 0) & (abs(e[:, 0]-x) < 60)]
            angle, r = np.degrees(np.arctan2(q[:, 2]-z, q[:, 0]-x)), np.hypot(q[:, 0]-x, q[:, 2]-z)
            angle = np.where(angle < -90, angle+360, angle)
            order = np.argsort(angle)
            a = np.linspace(angle.min()+.1, angle.max()-.1, 40)
            r, y = np.interp(a, angle[order], r[order]), np.interp(a, angle[order], q[order, 1])
            c, s = np.cos(np.radians(a)), np.sin(np.radians(a))
            n = np.column_stack((-c, np.full(40, side*.7), -s))
            # It begins a little under the edge, so its chords leave no slit. Wider inside, for the shoulder of a tyre that comes up.
            rows = [np.column_stack((x+(r+more)*c, y-side*deep, z+(r+more)*s)) for deep, more in (((.1, .2), (.8, .9), (2.4, 2.1), (7.5, 3.6)) if x < 0 else ((.05, .1), (.8, .15), (2.4, .25)))]
            car.parts[0][PAINT].add(np.stack(rows), np.stack([n]*len(rows)), (0,))


def blades(car, form, tris):
    """Fins in the openings of the nose, a lip under it, blades under the sills and the corners of the tail."""
    gloss = car.parts[0][GLOSS]
    ahead = tris[(tris[:, :, 0] > 150).all(1) & (tris[:, :, 2] < 62).all(1)]
    for side in (-1, 1):
        for z in (37., 42.2, 47.4):
            s = np.linspace(48., 94., 185)
            s = s[form.nose(np.column_stack((s, s, np.full(len(s), z)))) < -1.1]
            y = np.linspace(s[0], s[-1], 7)
            q = np.column_stack((np.zeros(7), side*y, np.full(7, z)))
            q[:, 0] = reach(ahead, q[:, 1:], 0)
            q = q+form(q, 0, TRIM)
            tip = q+np.array([4.4, side*2., 0.])*np.minimum(1., np.linspace(.5, 4.5, 7)[:, None])
            band(gloss, [q+[0, 0, -.5], tip+[0, 0, -.35], tip+[0, 0, .35], q+[0, 0, .5]], q-[3, 0, 0], (0,))
    # The lip follows the lowest line of the nose from arch to arch.
    for steps, lods in ((33, (0,)), (7, (2,))):
        y = np.linspace(-1., 1., steps)
        y = 93.5*(y*1.25-.25*y**3)
        x = reach(ahead, np.column_stack((y, np.full(steps, 16.5))), 0)
        q = np.column_stack((x, y, np.zeros(steps)))
        way = np.gradient(q, axis=0)
        n = unit(np.column_stack((abs(way[:, 1]), -way[:, 0]*np.sign(way[:, 1]), np.zeros(steps))))
        out = np.minimum(3.4, (232.2-x)/np.maximum(n[:, 0], .3))[:, None]
        rows = [q-n*1.5+[0, 0, 14.6], q+n*out+[0, 0, 13.3], q+n*out+[0, 0, 12.2], q-n*1.5+[0, 0, 11.8]]
        band(gloss, rows if steps > 13 else rows[:3], q-n*4+[0, 0, 12.8], lods)
    # The same under the corners of the tail, beside the diffuser.
    behind = tris[(tris[:, :, 0] < -170).all(1) & (tris[:, :, 2] < 40).all(1)]*[-1, 1, 1]
    for side in (-1, 1):
        y = np.linspace(66., 98., 9)
        x = -reach(behind, np.column_stack((side*y, np.full(9, 21.))), 0)
        q = np.column_stack((x, side*y, np.zeros(9)))
        way = np.gradient(q, axis=0)
        n = unit(np.column_stack((-abs(way[:, 1]), abs(way[:, 0])*side, np.zeros(9))))
        out = np.minimum(2.6, (232.2+x)/np.maximum(-n[:, 0], .3))[:, None]
        band(gloss, [q-n*1.5+[0, 0, 20.4], q+n*out+[0, 0, 19.2], q+n*out+[0, 0, 18.], q-n*1.5+[0, 0, 17.6]], q-n*4+[0, 0, 19.], (0,))
    low = tris[(tris[:, :, 2] < 24).all(1) & (abs(tris[:, :, 1]) > 80).all(1)]
    for side in (-1, 1):
        x = np.linspace(80., -90., 19)
        y = np.nanmin([reach(low*[1, side, 1], np.column_stack((x, np.full(19, z))), 1) for z in (13.8, 14.3, 14.8)], axis=0)
        y = np.where(np.isfinite(y), y, np.nanmedian(y))
        q = np.column_stack((x, side*y, np.zeros(19)))
        out = (.12*ramp(80., 62., x)*ramp(-90., -84., x))[:, None]*[0, side, 0]
        back = np.array([0, -side*1.2, 0])
        rows = [q+back+[0, 0, 15.8], q+out+[0, 0, 14.8], q+out+[0, 0, 13.8], q+back+[0, 0, 13.5]]
        band(gloss, rows, q+back*3+[0, 0, 14.6], (0,))


def band(sheet, rows, core, lods):
    """A bar with flat sides around a line of middles, one normal for each side."""
    for a, b in zip(rows, rows[1:]):
        q = np.stack((a, b))
        n = np.cross(np.gradient(q, axis=1), (b-a)[None])
        n = np.where(((n*(q-core)).sum(2) < 0)[..., None], -n, n)
        sheet.add(q, n, lods)
    many = (len(rows)+1)//2
    for end, next in ((0, 1), (-1, -2)):                               # and a lid on both ends
        q = np.array([[r[end] for r in rows[:many]], [r[end] for r in rows[:-many-1:-1]]])
        sheet.add(q, np.broadcast_to(rows[0][end]-rows[0][next], q.shape), lods)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    cli.add_argument('old', type=Path)
    cli.add_argument('new', type=Path)
    cli.add_argument('--check', action='store_true', help='compare with what is there and write nothing')
    args = cli.parse_args()
    build(args.old).write(args.new, args.check)

# synthetic project: chapters x sections files, ~words per section
import sys,os,random
out,nch,nsec,paras=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]),int(sys.argv[4])
R=random.Random(1); W="the measured correlation of particle pairs is shown as a function of energy and angle for several systems with a model that includes flow".split()
os.makedirs(out); lab=[]
def text(n): return " ".join(R.choice(W) for _ in range(n))
nbib=max(5,nch*nsec)
if nch==0:
    s="\\documentclass{article}\n\\begin{document}\n\\section{One}\\label{sec:a}\n"+text(80)+" See Section~\\ref{sec:a}.\n\\end{document}\n"
    open(out+"/main.tex","w").write(s); sys.exit()
m=["\\documentclass{book}","\\usepackage{graphicx,amsmath}","\\begin{document}"]
for c in range(nch):
    d=f"Ch{c:03d}"; os.makedirs(f"{out}/{d}/Figures")
    m.append(f"\\include{{{d}/main}}")
    L=[f"\\chapter{{Topic {c} in detail}}",f"\\label{{ch:{c}}}",text(60)]
    for s in range(nsec):
        L.append(f"\\input{{{d}/s{c:03d}x{s:02d}}}")
        S=[f"\\section{{Aspect {s} of topic {c}}}",f"\\label{{sec:{c}:{s}}}"]
        for p in range(paras):
            S+=[text(110)+f" See Eq.~\\eqref{{eq:{R.randrange(nch)}:{R.randrange(nsec)}:{R.randrange(paras)}}} and Ref.~\\cite{{key{R.randrange(nbib)}}}.",
                "\\begin{equation}",f"\\label{{eq:{c}:{s}:{p}}}","E = m c^2","\\end{equation}",""]
        S+=["\\begin{figure}",f"\\includegraphics{{{d}/Figures/f{c:03d}x{s:02d}.png}}",f"\\caption{{Figure {s}}}",f"\\label{{fig:{c}:{s}}}","\\end{figure}"]
        open(f"{out}/{d}/Figures/f{c:03d}x{s:02d}.png","wb").write(bytes([c%256,s%256]*50))
        open(f"{out}/{d}/s{c:03d}x{s:02d}.tex","w").write("\n".join(S)+"\n")
    open(f"{out}/{d}/main.tex","w").write("\n".join(L)+"\n")
m+=["\\bibliography{refs}","\\end{document}"]
open(out+"/main.tex","w").write("\n".join(m)+"\n")
open(out+"/refs.bib","w").write("".join(f"@article{{key{i},\n author={{A. Author}},\n title={{Title {i}}},\n year={{2020}}\n}}\n\n" for i in range(nbib)))

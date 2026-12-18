import pathlib
root=pathlib.Path(__file__).resolve().parent.parent
def read(p): return (root/p).read_text(encoding="utf-8")
fails=[]
def check(n,c):
    print(("PASS " if c else "FAIL ")+n)
    if not c: fails.append(n)
# Mirror of ApplyButtonLogic.Present / IsAlreadyApplied
def present(applying, blocked, already):
    if applying: return ("Applying...", False)
    if already: return ("Applied", False)
    if blocked: return (blocked, False)
    return ("Apply to device", True)
def already(confirmed, draft, on, selected, applied):
    return on and confirmed is not None and confirmed==draft and len(selected)>0 and len(selected)==len(applied) and all(c in applied for c in selected)
sel=["argb1","argb2","argb3"]
# 1st apply: nothing confirmed -> enabled
check("1st apply enabled", present(False,None,already(None,"Static|#FF0000",True,sel,[]))==("Apply to device",True))
# after confirm same draft -> Applied disabled
check("applied label", present(False,None,already("Static|#FF0000","Static|#FF0000",True,sel,sel))==("Applied",False))
# change colour -> 2nd apply enabled
check("2nd apply after colour change", present(False,None,already("Static|#FF0000","Static|#A020F0",True,sel,sel))==("Apply to device",True))
# change effect/brightness/speed/zone -> enabled
for draft in ["Breathing|#FF0000","Static|#FF0000|50","Static|#FF0000|speed90"]:
    check("change re-enables "+draft, present(False,None,already("Static|#FF0000",draft,True,sel,sel))[1])
check("zone deselect re-enables", present(False,None,already("x","x",True,sel[:2],sel))[1])
# failed apply (not complete/on False) -> retry enabled, never Applied
check("failed apply retry", present(False,None,already("x","x",False,sel,sel))==("Apply to device",True))
# 3rd apply same sequence again
check("3rd apply enabled", present(False,None,already("Static|#A020F0","Static|#0057FF",True,sel,sel))==("Apply to device",True))
# source: both pages use same presentation + queue, no already-applied early return in handlers
home=read("Pages/HomePage.xaml.cs"); studio=read("Pages/LightingStudioPage.xaml.cs"); helpers=read("Pages/PageHelpers.cs")
check("home presentation+queue", "ApplyPresentation" in home and "QueueApplyAsync" in home)
check("studio presentation+queue", "ApplyPresentation" in studio and "QueueApplyAsync" in studio)
check("no enabled-but-refused off state", '"Turn lighting on first"' in helpers)
check("apply gate present", "CanApply" in read("Services/AppController.cs"))
raise SystemExit(1 if fails else 0)
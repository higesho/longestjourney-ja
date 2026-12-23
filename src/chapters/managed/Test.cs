#if DFCJP_TEST
// 試験用（配布版には入らない）: 環境変数 DFCJP_DIR の cmd.txt を読んで操作し、out.txt に答える
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace DFCJP
{
    public static class Test
    {
        static readonly string D = Environment.GetEnvironmentVariable("DFCJP_DIR");
        static readonly Dictionary<string, int> keys = new Dictionary<string, int>();
        static readonly HashSet<string> drawn = new HashSet<string>();
        static bool init;

        public static void Drawn(UILabel l, string s)
        {
            if (D == null || string.IsNullOrEmpty(s) || !drawn.Add(s)) return;
            File.AppendAllText(D + "/drawn.txt", SceneManager.GetActiveScene().name + "\t" + l.name + "\t" + s.Replace("\n", "\\n") + "\n");
        }
        static bool KeyDown(string d) { int f; return keys.TryGetValue(d, out f) && Time.frameCount - f <= 1 && Time.frameCount >= f || KeyDownO(d); }
        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        static bool KeyDownO(string d) { for (int i = 0; i < 9; i++) if (d == null) keys[d + i] = i; return d == null; }

        static bool BtnDown(string d) { int f; return keys.TryGetValue(d, out f) && Time.frameCount - f <= 1 && Time.frameCount >= f || BtnDownO(d); }
        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        static bool BtnDownO(string d) { for (int i = 0; i < 9; i++) if (d == null) keys[d + i] = i + 1; return d == null; }

        public static void Tick()
        {
            if (D == null) return;
            if (!init)
            {
                init = true; Application.runInBackground = true;
                const BindingFlags A = BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public;
                var m = typeof(cInput).GetMethod("GetKeyDown", A, null, new[] { typeof(string) }, null);
                Loader.Log("key hook " + Native.Hook(m.MethodHandle.GetFunctionPointer(), typeof(Test).GetMethod("KeyDown", A).MethodHandle.GetFunctionPointer(), typeof(Test).GetMethod("KeyDownO", A).MethodHandle.GetFunctionPointer()));
            }
            if (keys.Count == 0)
            {
                keys["-"] = -9; const BindingFlags A = BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public;
                var m = typeof(cInput).GetMethod("GetButtonDown", A, null, new[] { typeof(string) }, null);
                Loader.Log("btn hook " + Native.Hook(m.MethodHandle.GetFunctionPointer(), typeof(Test).GetMethod("BtnDown", A).MethodHandle.GetFunctionPointer(), typeof(Test).GetMethod("BtnDownO", A).MethodHandle.GetFunctionPointer()));
            }
            var f = D + "/cmd.txt";
            if (Time.frameCount % 5 != 0 || !File.Exists(f)) return;
            string c; try { c = File.ReadAllText(f, Encoding.UTF8).Trim(); File.Delete(f); } catch { return; }
            string r; try { r = Run(c); } catch (Exception e) { r = "ERR " + e; }
            File.WriteAllText(D + "/out.tmp", r, Encoding.UTF8);
            File.Delete(D + "/out.txt"); File.Move(D + "/out.tmp", D + "/out.txt");
        }
        static string Path_(Transform t) { return t.parent == null ? t.name : Path_(t.parent) + "/" + t.name; }
        static IEnumerable<UILabel> Labels() { return UnityEngine.Object.FindObjectsOfType<UILabel>().Where(l => l.enabled && l.isVisible && l.finalAlpha > 0.01f); }
        static string Run(string c)
        {
            var a = c.Split(new[] { ' ' }, 2); var x = a.Length > 1 ? a[1] : "";
            switch (a[0])
            {
                case "shot": Application.CaptureScreenshot(x); return "ok";
                case "info": return SceneManager.GetActiveScene().name + " " + Screen.width + "x" + Screen.height + " f" + Time.frameCount + " t" + Time.realtimeSinceStartup + " fmv " + FmvPlayer.IsPlaying + " loading " + Application.isLoadingLevel;
                case "labels":
                    return string.Join("\n", Labels().Select(l => Path_(l.transform) + "\t" + l.width + "x" + l.height + " f" + l.fontSize + " " + l.overflowMethod + " " + (l.trueTypeFont ? l.trueTypeFont.name : l.bitmapFont ? "bitmap:" + l.bitmapFont.name : "-") + "\t" + l.text.Replace("\n", "\\n") + "\t" + l.processedText.Replace("\n", "\\n")).ToArray());
                case "alllabels":
                    return string.Join("\n", Resources.FindObjectsOfTypeAll(typeof(UILabel)).Cast<UILabel>().Select(l => Path_(l.transform) + "\t" + l.gameObject.activeInHierarchy + "\t" + (l.trueTypeFont ? l.trueTypeFont.name : l.bitmapFont ? "bitmap:" + l.bitmapFont.name : "-") + "\t" + l.text.Replace("\n", "\\n")).ToArray());
                case "click":   // 文字か名前が一致する物を押す
                    foreach (var l in Labels()) if (l.text == x || l.name == x || Path_(l.transform).EndsWith(x))
                        { var g = l.transform; while (g != null && g.GetComponent<Collider>() == null && g.GetComponent<BoxCollider2D>() == null) g = g.parent;
                          if (g == null) return "no collider " + Path_(l.transform);
                          g.gameObject.SendMessage("OnHover", true, SendMessageOptions.DontRequireReceiver); g.gameObject.SendMessage("OnPress", true, SendMessageOptions.DontRequireReceiver); g.gameObject.SendMessage("OnPress", false, SendMessageOptions.DontRequireReceiver); g.gameObject.SendMessage("OnClick", SendMessageOptions.DontRequireReceiver); return "clicked " + Path_(g); }
                    return "not found";
                case "send": { var b = x.Split(' '); var g = GameObject.Find(b[0]); if (g == null) return "no object"; g.SendMessage(b[1], SendMessageOptions.DontRequireReceiver); return "ok"; }
                case "res": { var b = x.Split('x'); Screen.SetResolution(int.Parse(b[0]), int.Parse(b[1]), false); return "ok"; }
                case "key": keys[x] = Time.frameCount + 1; return "ok";
                case "scene": SceneManager.LoadScene(x); return "ok";
                case "time": Time.timeScale = float.Parse(x); return "ok";
                case "load": { var b = x.Split(' '); GameSettings.Instance.PrivacyMode = true; var tc = UnityEngine.Object.FindObjectOfType<TitleScreenController>(); if (tc == null) return "no title"; tc.LoadScene(b[0], b[1]); return "ok"; }
                case "off": GameSettings.Instance.PrivacyMode = true; return "privacy " + GameSettings.Instance.PrivacyMode;
                case "texts": return string.Join("\n", Resources.FindObjectsOfTypeAll(typeof(TextMesh)).Cast<TextMesh>().Select(l => "TM " + Path_(l.transform) + "\t" + l.text.Replace("\n", "\\n")).ToArray());
                case "menu": MenuGUI.Locked = false; MenuGUI.Instance.ToggleMenu(null, true); return "menu " + MenuGUI.Instance.MenuIsActive;
                case "journal":
                    { var A = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public; var jg = JournalGUI.Instance ?? Resources.FindObjectsOfTypeAll(typeof(JournalGUI)).Cast<JournalGUI>().FirstOrDefault(); if (jg == null) return "no gui"; if (Journal.Current == null) return "no journal " + jg.gameObject.activeInHierarchy;
                      typeof(Journal).GetProperty("Text", A).GetSetMethod(true).Invoke(Journal.Current, new object[] { Tr.Line(new Guid(x), null) });
                      typeof(JournalGUI).GetMethod("Show", A, null, new[] { typeof(int) }, null).Invoke(jg, new object[] { 0 }); return "ok"; }
                case "bios":
                    { var A = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public; var ch = Resources.FindObjectsOfTypeAll(typeof(CharacterInfoHandler)).Cast<CharacterInfoHandler>().First(q => q.gameObject.activeInHierarchy);
                      var ct = GameSettings.Instance.Content; int n0 = ct.Count; foreach (var b in ch.CharacterBios) if (!string.IsNullOrEmpty(b.Sku) && !ct.Any(q => q.Sku == b.Sku)) ct.Add(new DreamfallChapters.Data.ContentData { Sku = b.Sku });
                      try { ch.PopulateInfoEntries(int.Parse(x)); } finally { ct.RemoveRange(n0, ct.Count - n0); }
                      return string.Join("\n", ch.Entries.Select(q => q.Name + "\t" + (q.BioText ?? "").Length + "\t" + (Tr.Ui(q.Name ?? "") ?? "-")).ToArray()); }
                case "bio":
                    { var A = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public; var ch = Resources.FindObjectsOfTypeAll(typeof(CharacterInfoHandler)).Cast<CharacterInfoHandler>().First(q => q.gameObject.activeInHierarchy);
                      ch.StartCoroutine((System.Collections.IEnumerator)typeof(CharacterInfoHandler).GetMethod("ShowFullInfo", A).Invoke(ch, new object[] { x == "-" ? null : ch.Entries[int.Parse(x)] })); return "ok"; }
                case "jr":
                    { var A = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public; var jh = JournalHandler.Instance; var ae = typeof(JournalHandler).GetMethod("AddEntry", A);
                      foreach (var q in x.Split(',')) { var g = new Guid(q); var tx = Tr.Line(g, null); if (tx.Contains("[---]")) ae.Invoke(jh, new object[] { tx.Split(new[] { "[---]" }, StringSplitOptions.None)[1], new SerializableGuid(g) }); else { var je = jh.Entries[jh.Entries.Count - 1]; je.UpdateText(je.FullText.Insert(je.FullText.Length - 1, "\n\n" + tx)); } }
                      typeof(JournalHandler).GetMethod("UpdateEntryWidgets", A).Invoke(jh, null); return "entries " + jh.Entries.Count; }
                case "gm": MenuGUI.Locked = false; if (x == "off") GameMenuHandler.Instance.Toggle(false); else GameMenuHandler.Instance.Toggle(true, (GameMenuHandler.GameMenuPage)int.Parse(x)); return "ok";
                case "jt": return JournalHandler.Instance.Entries[int.Parse(x)].FullText.Replace("\n", "\\n");
                case "je": JournalHandler.Instance.StartCoroutine(JournalHandler.Instance.ShowFullEntry(JournalHandler.Instance.Entries[int.Parse(x)])); return JournalHandler.Instance.Entries[int.Parse(x)].TitleText;
                case "goal": if (CurrentGoals.Instance == null) return "no goals"; foreach (var q in Resources.FindObjectsOfTypeAll(typeof(ChapterGoals))) Loader.Log("goals " + q.name); GuiMissionPopup.Instance.GetType(); return "goals " + (CurrentGoals.Instance.Goals == null ? -1 : CurrentGoals.Instance.Goals.Count);
                case "bal": DecisionGui.Instance.ShowBalance(x); return "ok";
                case "cons": DecisionGui.Instance.ShowConsequenceAnimation(x); return "ok";
                case "fmv": foreach (var o in Resources.FindObjectsOfTypeAll(typeof(MovieTexture))) if (o.name == x) { FmvPlayer.StartFmvs(new[] { (MovieTexture)o }); return "ok"; } return "no movie";
                case "tex": { var n = 0; foreach (var o in Resources.FindObjectsOfTypeAll(typeof(MovieTexture))) { n++; Loader.Log("movie " + o.name + " " + ((MovieTexture)o).duration); } return "movies " + n; }
            }
            return "?";
        }
    }
}
#endif

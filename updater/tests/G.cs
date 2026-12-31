using System; using System.IO; using System.Reflection; using System.Runtime.InteropServices; using System.Windows.Forms; using System.Drawing; using System.Linq;
class G { [DllImport("fake")] static extern void fake_set(int fd);
 static void Main(string[] a){ var keep=new FileStream(a[0],FileMode.Open,FileAccess.ReadWrite,FileShare.ReadWrite,1,true);
  GC.SuppressFinalize(keep); var k2=new FileStream(a[0],FileMode.Open,FileAccess.ReadWrite,FileShare.ReadWrite,1,true); GC.SuppressFinalize(k2);
  var asm=Assembly.LoadFrom("gui/VRX-Updater.exe"); var f=(Form)Activator.CreateInstance(asm.GetType("VrxUpdater.MainForm"),new object[]{null});
  Action<string> shot=nm=>{var b=new Bitmap(f.Width,f.Height); using(var g=Graphics.FromImage(b)) g.CopyFromScreen(f.Location,Point.Empty,f.Size); b.Save(nm);};
  int n=0; var t=new Timer{Interval=1500}; Func<string,Button> btn=s=>(Button)f.GetType().GetField(s,BindingFlags.NonPublic|BindingFlags.Instance).GetValue(f);
  t.Tick+=(s,e)=>{ n++; Console.WriteLine(n+" flash="+btn("flash").Enabled+" log="+((TextBox)f.GetType().GetField("logBox",BindingFlags.NonPublic|BindingFlags.Instance).GetValue(f)).Text.Replace("\r\n"," | ")); if(n==1){Console.WriteLine("flash enabled w/o receiver: "+btn("flash").Enabled); shot("g1.png"); fake_set((int)keep.SafeFileHandle.DangerousGetHandle());}  if(n==99) fake_set((int)k2.SafeFileHandle.DangerousGetHandle()); if(n==3) btn("flash").PerformClick(); if(n==4){ f.Close(); Console.WriteLine("open while busy: "+f.Visible);} if(n==9){shot("g2.png"); Environment.Exit(0);} }; t.Start(); Application.Run(f);} }

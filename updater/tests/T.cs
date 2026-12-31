using System; using System.IO; using System.Reflection; using System.Runtime.InteropServices; using System.Runtime.Serialization; using System.Windows.Forms; using Microsoft.Win32.SafeHandles; using VrxUpdater;
class T {
 [DllImport("fake")] static extern void fake_set(int fd);
 static void Main(string[] a){
  var keep=new FileStream(a[1],FileMode.Open,FileAccess.ReadWrite,FileShare.ReadWrite,1,true); int fd=(int)keep.SafeFileHandle.DangerousGetHandle();
  if(a[0]=="official"){ Official(a[2],a[3],fd); return; }
  fake_set(fd);
  try{ var p=HidLink.Find(); if(p.Count!=1) throw new Exception("found "+p.Count);
   using(var l=new HidLink(p[0])){ var f=new Flasher(l,s=>Console.WriteLine("  "+s),x=>{ if(x<0||x>100) throw new Exception("bar");}){SettleMs=20,ReplyTimeoutMs=700};
    try{ if(a[0]=="check") f.Check(); else f.Flash(FirmwareImage.Load(a[2])); Console.WriteLine("  OK"); }
    catch(FlashException e){ Console.WriteLine("  FAILED touched="+f.Touched+": "+e.Message);} }
  }catch(Exception e){Console.WriteLine("  EXC "+e);} Environment.Exit(0); }
 const BindingFlags B=BindingFlags.Instance|BindingFlags.NonPublic|BindingFlags.Public;
 static void Official(string exe,string hex,int fd){
  var asm=Assembly.LoadFrom(exe); var ft=asm.GetType("IAP_Demo.IAPDemo"); var ht=asm.GetType("IAP_Demo.Hid");
  var hid=Activator.CreateInstance(ht); Action<object,string,object> set=(o,n,v)=>o.GetType().GetField(n,B).SetValue(o,v);
  set(hid,"hidDevice",new FileStream(new SafeFileHandle((IntPtr)fd,false),FileAccess.ReadWrite,65,true)); set(hid,"outputReportLength",65); set(hid,"inputReportLength",65); set(hid,"recvBuff",new byte[65]); set(hid,"deviceOpened",true);
  ht.GetMethod("BeginAsyncRead",B).Invoke(hid,null);
  var form=FormatterServices.GetUninitializedObject(ft); set(form,"oSp",hid); set(form,"frm_Progress",Activator.CreateInstance(asm.GetType("IAP_Demo.ProgressBarForm")));
  Func<string,object[],object> call=(n,x)=>ft.GetMethod(n,B).Invoke(form,x);
  var parts=call("AddValueHex",new object[]{hex});
  Console.WriteLine("  A0 "+call("EnterIAPModeUSB",null)); Console.WriteLine("  A7 "+call("GetAppAddrFromIAP",new object[]{0x08005000u})); Console.WriteLine("  A1 "+call("BeginDownUSB",null));
  Console.WriteLine("  data "+call("DownloadDataToDeviceUSB",new object[]{0u,parts})); Console.WriteLine("  A4 "+call("DownloadEndUSB",null));
  Console.WriteLine("  crc "+call("CRCVerifyUSB",new object[]{0u,parts})); Console.WriteLine("  A6 "+call("JumpToAppUSB",null)); Environment.Exit(0); }
}

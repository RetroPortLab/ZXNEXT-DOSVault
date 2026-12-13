using System; using System.Drawing; using System.Drawing.Drawing2D; using System.Drawing.Imaging; using System.Drawing.Text; using System.IO;
public static class Art {
 const int W=1032,H=432;
 static Color C(int r,int g,int b){return Color.FromArgb(r,g,b);}
 static Color A(int a,int r,int g,int b){return Color.FromArgb(a,r,g,b);}
 static Graphics Gr(Bitmap b){var g=Graphics.FromImage(b);g.SmoothingMode=SmoothingMode.AntiAlias;g.TextRenderingHint=TextRenderingHint.AntiAlias;g.InterpolationMode=InterpolationMode.HighQualityBicubic;g.PixelOffsetMode=PixelOffsetMode.HighQuality;return g;}
 static void Navy(Graphics g){g.Clear(C(36,36,109));g.FillRectangle(new SolidBrush(C(0,0,72)),0,336,W,96);}
 static GraphicsPath RR(float x,float y,float w,float h,float r){var p=new GraphicsPath();p.AddArc(x,y,2*r,2*r,180,90);p.AddArc(x+w-2*r,y,2*r,2*r,270,90);p.AddArc(x+w-2*r,y+h-2*r,2*r,2*r,0,90);p.AddArc(x,y+h-2*r,2*r,2*r,90,90);p.CloseFigure();return p;}
 static void Box(Graphics g,float x,float y,float w,float h,float r,Color a,Color b,Color line,float lw){using(var p=RR(x,y,w,h,r)){using(var br=new LinearGradientBrush(new RectangleF(x-1,y-1,w+2,h+2),a,b,90f))g.FillPath(br,p);if(lw>0)g.DrawPath(new Pen(line,lw),p);}}
 static void Disc(Graphics g,float cx,float cy,float r,Color a,Color b,float ang){using(var br=new LinearGradientBrush(new RectangleF(cx-r-1,cy-r-1,2*r+2,2*r+2),a,b,ang))g.FillEllipse(br,cx-r,cy-r,2*r,2*r);}
 static void Ring(Graphics g,float cx,float cy,float r,float w,Color c){g.DrawEllipse(new Pen(c,w),cx-r,cy-r,2*r,2*r);}
 static void Text(Graphics g,string s,string font,float size,FontStyle st,float cx,float cy,Color fill,Color edge,float ew){
  using(var p=new GraphicsPath()){p.AddString(s,new FontFamily(font),(int)st,size,new PointF(0,0),StringFormat.GenericTypographic);var b=p.GetBounds();var m=new Matrix();m.Translate(cx-b.X-b.Width/2,cy-b.Y-b.Height/2);p.Transform(m);
   if(ew>0){var pn=new Pen(edge,ew);pn.LineJoin=LineJoin.Round;g.DrawPath(pn,p);}g.FillPath(new SolidBrush(fill),p);}}
 static void Gold(Graphics g,string s,float size,float cx,float cy){
  using(var p=new GraphicsPath()){p.AddString(s,new FontFamily("Arial Black"),0,size,new PointF(0,0),StringFormat.GenericTypographic);var b=p.GetBounds();var m=new Matrix();m.Translate(cx-b.X-b.Width/2,cy-b.Y-b.Height/2);p.Transform(m);b=p.GetBounds();
   var pn=new Pen(C(30,14,0),14);pn.LineJoin=LineJoin.Round;g.DrawPath(pn,p);using(var br=new LinearGradientBrush(new RectangleF(b.X,b.Y-2,b.Width,b.Height+4),C(255,244,150),C(224,120,16),90f))g.FillPath(br,p);}}
 static void Door(Graphics g,float cx,float cy,float r,bool wheel){
  Disc(g,cx+6,cy+10,r*1.04f,A(130,0,0,20),A(130,0,0,20),0);
  Disc(g,cx,cy,r,C(236,240,246),C(84,92,108),60f);Ring(g,cx,cy,r,4,C(30,34,46));
  Disc(g,cx,cy,r*.86f,C(96,106,124),C(190,198,212),60f);Ring(g,cx,cy,r*.86f,3,C(40,46,60));
  for(int i=0;i<16;i++){double t=i*Math.PI/8+.2;float bx=cx+(float)Math.Cos(t)*r*.93f,by=cy+(float)Math.Sin(t)*r*.93f;Disc(g,bx,by,r*.038f,C(250,250,255),C(60,66,80),50f);}
  Disc(g,cx,cy,r*.74f,C(214,220,230),C(118,128,146),60f);Ring(g,cx,cy,r*.74f,3,C(60,68,84));
  if(!wheel)return;
  for(int i=0;i<5;i++){double t=i*2*Math.PI/5-Math.PI/2;float x2=cx+(float)Math.Cos(t)*r*.60f,y2=cy+(float)Math.Sin(t)*r*.60f;
   var d=new Pen(C(50,40,20),r*.12f);d.EndCap=LineCap.Round;g.DrawLine(d,cx,cy,x2,y2);var l=new Pen(C(236,186,70),r*.075f);l.EndCap=LineCap.Round;g.DrawLine(l,cx,cy,x2,y2);Disc(g,x2,y2,r*.085f,C(255,236,150),C(170,96,10),60f);Ring(g,x2,y2,r*.085f,2,C(50,40,20));}
  Ring(g,cx,cy,r*.40f,r*.10f,C(50,40,20));Ring(g,cx,cy,r*.40f,r*.065f,C(232,176,56));
  Disc(g,cx,cy,r*.17f,C(255,240,170),C(180,104,16),60f);Ring(g,cx,cy,r*.17f,3,C(50,40,20));
 }
 static void Floppy(Graphics g,float x,float y,float s,Color a,Color b,string l1,string l2){
  Box(g,x,y,s,s,s*.03f,a,b,C(10,10,18),3);
  Box(g,x+s*.26f,y+2,s*.5f,s*.32f,s*.015f,C(236,240,246),C(140,148,162),C(40,44,56),2);
  g.FillRectangle(new SolidBrush(C(30,32,44)),x+s*.58f,y+s*.05f,s*.10f,s*.22f);
  Box(g,x+s*.12f,y+s*.42f,s*.76f,s*.56f,s*.02f,C(252,250,240),C(226,222,206),C(60,60,60),1.5f);
  g.FillRectangle(new SolidBrush(C(214,40,40)),x+s*.12f,y+s*.42f,s*.76f,s*.11f);
  for(int i=0;i<3;i++)g.DrawLine(new Pen(C(150,170,210),Math.Max(1f,s*.008f)),x+s*.17f,y+s*(.68f+i*.11f),x+s*.83f,y+s*(.68f+i*.11f));
  if(l1!=null)Text(g,l1,"Arial",s*.135f,FontStyle.Bold,x+s*.5f,y+s*.64f,C(16,20,60),C(0,0,0),0);
  if(l2!=null)Text(g,l2,"Arial",s*.085f,FontStyle.Bold,x+s*.5f,y+s*.82f,C(60,60,80),C(0,0,0),0);
 }
 static void Crt(Graphics g,float x,float y,float w,float h,Color glass,Action<Graphics,RectangleF> draw){
  Box(g,x,y,w,h,w*.05f,C(240,232,208),C(188,176,146),C(70,62,46),3);
  float m=w*.085f;Box(g,x+m*.6f,y+m*.6f,w-m*1.2f,h-m*1.9f,w*.04f,C(150,140,114),C(206,196,168),C(90,80,60),2);
  var s=new RectangleF(x+m,y+m,w-2*m,h-m*2.7f);using(var p=RR(s.X,s.Y,s.Width,s.Height,w*.035f)){g.FillPath(new SolidBrush(glass),p);var st=g.Save();g.SetClip(p);draw(g,s);g.FillPolygon(new SolidBrush(A(26,255,255,255)),new PointF[]{new PointF(s.X,s.Y),new PointF(s.X+s.Width*.45f,s.Y),new PointF(s.X+s.Width*.15f,s.Bottom),new PointF(s.X,s.Bottom)});g.Restore(st);g.DrawPath(new Pen(C(20,20,20),3),p);}
  Disc(g,x+w-m*1.2f,y+h-m*.7f,w*.012f,C(120,255,120),C(40,200,60),90f);
 }
 static void Tower(Graphics g,float x,float y,float w,float h){
  g.FillPolygon(new SolidBrush(C(150,140,114)),new PointF[]{new PointF(x+w,y+6),new PointF(x+w+34,y-10),new PointF(x+w+34,y+h-22),new PointF(x+w,y+h)});g.FillPolygon(new SolidBrush(C(250,244,224)),new PointF[]{new PointF(x,y+4),new PointF(x+34,y-10),new PointF(x+w+34,y-10),new PointF(x+w,y+4)});
  Box(g,x,y,w,h,8,C(238,230,206),C(198,186,158),C(70,62,46),3);
  Box(g,x+14,y+18,w-28,34,3,C(206,196,168),C(228,220,194),C(90,80,60),2);g.FillRectangle(new SolidBrush(C(30,30,30)),x+26,y+32,w-52,5);g.FillRectangle(new SolidBrush(C(60,200,80)),x+26,y+42,8,5);
  Box(g,x+14,y+60,w-28,34,3,C(206,196,168),C(228,220,194),C(90,80,60),2);g.FillRectangle(new SolidBrush(C(40,36,30)),x+34,y+74,w-68,7);
  Box(g,x+18,y+112,64,36,3,C(20,20,20),C(40,10,10),C(60,50,40),2);Text(g,"66","Consolas",38,FontStyle.Bold,x+50,y+130,C(255,60,40),C(0,0,0),0);
  Box(g,x+w-44,y+114,28,14,3,C(120,200,120),C(60,140,60),C(60,50,40),2);Box(g,x+w-44,y+134,28,14,3,C(230,120,60),C(180,70,30),C(60,50,40),2);
  for(int i=0;i<6;i++)g.DrawLine(new Pen(C(140,130,104),4),x+22,y+h-80+i*12,x+w-22,y+h-80+i*12);
 }
 static void Keys(Graphics g,float x,float y,float w,float h){
  g.FillPolygon(new SolidBrush(C(206,196,168)),new PointF[]{new PointF(x+18,y),new PointF(x+w-18,y),new PointF(x+w,y+h),new PointF(x,y+h)});g.DrawPolygon(new Pen(C(70,62,46),3),new PointF[]{new PointF(x+18,y),new PointF(x+w-18,y),new PointF(x+w,y+h),new PointF(x,y+h)});
  for(int r=0;r<4;r++){float yy=y+8+r*(h-12)/4,ins=18-16f*r/4;int n=22;float cw=(w-2*ins-16)/n;for(int i=0;i<n;i++){if(i==15||i==18)continue;g.FillRectangle(new SolidBrush((i==0||i==14)?C(170,160,134):C(246,242,226)),x+ins+8+i*cw,yy,cw-4,(h-12)/4-5);}}
 }
 static void Prompt(Graphics g,RectangleF s,string[] t,float size,Color c){float y=s.Y+size*.5f;foreach(var l in t){g.DrawString(l,new Font("Consolas",size,FontStyle.Bold,GraphicsUnit.Pixel),new SolidBrush(c),s.X+size*.35f,y,StringFormat.GenericTypographic);y+=size*1.2f;}}
 static void Save(Bitmap big,string f){var b=new Bitmap(258,108,PixelFormat.Format24bppRgb);using(var g=Gr(b)){var ia=new ImageAttributes();ia.SetWrapMode(WrapMode.TileFlipXY);g.DrawImage(big,new Rectangle(0,0,258,108),0,0,W,H,GraphicsUnit.Pixel,ia);}
  var o=new byte[258*108*3];int n=0;for(int y=0;y<108;y++)for(int x=0;x<258;x++){var c=b.GetPixel(x,y);o[n++]=c.R;o[n++]=c.G;o[n++]=c.B;}File.WriteAllBytes(f,o);}
 public static void Make(string dir,Func<string,Bitmap> photo){
  for(int k=1;k<=6;k++){var b=new Bitmap(W,H,PixelFormat.Format32bppArgb);using(var g=Gr(b)){Navy(g);
   if(k==1){ // the vault door and the name
    Door(g,212,214,188,true);Gold(g,"NEXT",92,706,104);Gold(g,"DOS",112,706,212);Gold(g,"VAULT",112,706,326);}
   if(k==2){ // a 486 on a desk
    g.FillEllipse(new SolidBrush(A(110,0,0,30)),150,370,760,50);Tower(g,700,44,170,346);
    Box(g,350,296,130,40,8,C(190,180,150),C(150,140,114),C(70,62,46),3);
    Crt(g,220,14,390,300,C(0,0,0),(q,s)=>Prompt(q,s,new string[]{"C:\\>cd vault","C:\\VAULT>dir","DOOM   HEXEN","DUKE3D WOLF3D"},40,C(200,205,210)));
    Keys(g,190,342,470,74);}
   if(k==3){ // the open vault, full of disks
    g.Clear(C(14,14,40));Box(g,0,0,W,H,1,C(60,66,84),C(24,28,44),C(0,0,0),0);
    for(int y=0;y<H;y+=72)for(int x=-(y/72%2)*80;x<W;x+=160)g.DrawRectangle(new Pen(C(30,34,52),3),x,y,160,72);
    float cx=580,cy=216;Disc(g,cx,cy,206,C(230,234,242),C(90,98,114),60f);Ring(g,cx,cy,206,4,C(20,22,34));
    using(var p=new GraphicsPath()){p.AddEllipse(cx-176,cy-176,352,352);using(var br=new PathGradientBrush(p)){br.CenterColor=C(255,250,200);br.SurroundColors=new Color[]{C(214,120,10)};g.FillPath(br,p);}
     var st=g.Save();g.SetClip(p);g.FillRectangle(new SolidBrush(C(120,60,8)),cx-200,cy+104,400,90);
     Floppy(g,cx-146,cy-20,128,C(50,60,200),C(20,26,110),null,null);Floppy(g,cx+22,cy-16,124,C(40,150,70),C(14,70,30),null,null);Floppy(g,cx-70,cy-60,142,C(60,62,74),C(22,24,34),"DOS","VAULT");
     Floppy(g,cx-104,cy+72,116,C(200,50,50),C(110,14,20),null,null);Floppy(g,cx-4,cy+82,112,C(230,140,30),C(140,70,10),null,null);g.Restore(st);}
    Ring(g,cx,cy,176,5,C(40,30,20));
    var s2=g.Save();g.TranslateTransform(190,216);g.ScaleTransform(.62f,1f);Door(g,0,0,196,true);g.Restore(s2);
    Box(g,338,170,58,24,4,C(200,206,218),C(90,98,114),C(20,22,34),3);Box(g,338,240,58,24,4,C(200,206,218),C(90,98,114),C(20,22,34),3);
    Box(g,820,96,170,240,8,C(120,130,150),C(70,78,96),C(20,22,34),4);Box(g,840,116,130,44,4,C(10,30,10),C(0,50,16),C(20,22,34),3);Text(g,"1993","Consolas",42,FontStyle.Bold,905,138,C(110,255,130),C(0,0,0),0);
    for(int r=0;r<4;r++)for(int c=0;c<3;c++)Box(g,842+c*45,176+r*38,36,29,4,C(244,246,250),C(168,176,192),C(40,46,60),2);}
   if(k==4){ // one big floppy disk
    var st=g.Save();g.TranslateTransform(250,218);g.RotateTransform(-8);Floppy(g,-180,-180,360,C(70,74,90),C(24,26,38),"NEXTDOS","VAULT");g.Restore(st);
    Gold(g,"NEXT",84,728,108);Gold(g,"DOS",100,728,210);Gold(g,"VAULT",100,728,316);}
   if(k==5){ // the screen alone
    g.Clear(C(0,0,0));Box(g,0,0,W,H,1,C(0,0,146),C(0,0,146),C(0,0,0),0);
    g.DrawRectangle(new Pen(C(182,182,182),6),28,24,W-56,H-48);g.DrawRectangle(new Pen(C(182,182,182),6),42,38,W-84,H-76);
    Text(g,"NEXTDOSVAULT","Consolas",128,FontStyle.Bold,W/2,128,C(255,255,73),C(0,0,73),8);
    g.FillRectangle(new SolidBrush(C(0,146,146)),90,200,W-180,60);Text(g,"CLASSIC PC GAMES","Consolas",54,FontStyle.Bold,W/2,230,C(255,255,255),C(0,0,0),0);
    Text(g,"C:\\>","Consolas",74,FontStyle.Bold,190,328,C(220,220,220),C(0,0,0),0);g.FillRectangle(new SolidBrush(C(220,220,220)),282,344,44,12);
    Text(g,"640K OK","Consolas",54,FontStyle.Bold,800,328,C(85,255,85),C(0,0,0),0);}
   if(k==6){ // the photo in the vault
    Door(g,516,214,204,false);var im=photo(null);float h=300,w=im.Width*h/im.Height;g.DrawImage(im,516-w/2,62,w,h);
    }
  }Save(b,Path.Combine(dir,"p"+k+".rgb"));b.Save(Path.Combine(dir,"big"+k+".png"));}
 }
}
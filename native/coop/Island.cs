using System;
using System.Globalization;
using System.IO;
using System.Windows;
using System.Windows.Media;

// Original, resolution-independent scenery for the launcher.
static class Island
{
    static Color C(string value) { return (Color)ColorConverter.ConvertFromString("#" + value); }
    static Brush B(string value) { return new SolidColorBrush(C(value)); }
    static LinearGradientBrush Fade(string a,string b)
    {
        return new LinearGradientBrush(C(a), C(b), 90);
    }
    static void Shape(DrawingContext dc, Brush fill, string data)
    {
        dc.DrawGeometry(fill,null,Geometry.Parse(data));
    }
    static void Palm(DrawingContext dc, double x, double y, double scale, bool reverse, Brush ink)
    {
        dc.PushTransform(new TranslateTransform(x,y));
        dc.PushTransform(new ScaleTransform(reverse ? -scale : scale,scale));
        Shape(dc,ink,"M-78,294 Q-52,148 -6,0 L6,0 Q-32,174 -36,294 Z");
        string leaf="M0,0 Q58,-66 139,0 Q109,-11 97,-9 L80,-23 89,-9 66,-10 51,-21 57,-9 38,-8 29,-14 33,-7 Q15,-5 0,0Z";
        foreach(double a in new double[]{-38.0, 3, 40, 80, 137, 181, 223})
        {
            dc.PushTransform(new RotateTransform(a));
            Shape(dc,ink,leaf);
            dc.Pop();
        }
        dc.DrawEllipse(ink,null,new Point(1,3),9,9);
        dc.Pop(); dc.Pop();
    }
    static void Lettering(DrawingContext dc, string title, double y, double width, Brush fill, Typeface face, double border)
    {
        var ft = new FormattedText(title,CultureInfo.InvariantCulture,FlowDirection.LeftToRight,face,100,Brushes.White,1.0);
        var geo=ft.BuildGeometry(new Point(0,0));
        Rect r=geo.Bounds;
        double scale=width/r.Width;
        var matrix=new Matrix();
        matrix.Translate(-r.Left,-r.Top);
        matrix.Scale(scale,scale);
        matrix.Translate((406-width)/2,y);
        geo.Transform = new MatrixTransform(matrix);
        var outline=new Pen(B("211538"),border) { LineJoin=PenLineJoin.Round };
        dc.PushTransform(new TranslateTransform(0,5));
        dc.DrawGeometry(B("592444"),outline,geo);
        dc.Pop();
        dc.DrawGeometry(fill,outline,geo);
        dc.DrawGeometry(fill,null,geo);
    }
    public static ImageSource Make(string folder)
    {
        var scene=new DrawingGroup();
        using(var dc=scene.Open())
        {
            dc.PushClip(new RectangleGeometry(new Rect(0,0,406,606)));
            var sky=Fade("20204F","FFB662");
            sky.GradientStops.Insert(1,new GradientStop(C("563386"),.34));
            sky.GradientStops.Insert(2,new GradientStop(C("B45099"),.64));
            sky.GradientStops.Insert(3,new GradientStop(C("FF8067"),.85));
            dc.DrawRectangle(sky,null,new Rect(0,0,406,419));
            var rand=new Random(917);
            for(int i=0;i<74;i++)
            {
                double radius=rand.NextDouble()*1.35+.3;
                dc.DrawEllipse(B("9CFFE4CD"),null,new Point(rand.Next(406),rand.Next(285)),radius,radius);
            }
            var halo=new RadialGradientBrush(C("DFFFDE6C"),C("00FF964D"));
            dc.DrawEllipse(halo,null,new Point(223,352),188,161);
            dc.DrawEllipse(Fade("FFF9BF","FFC960"),null,new Point(220,350),65,65);
            Shape(dc,B("96FFBC82"),"M0,295 Q39,285 64,296 Q93,292 126,299 L18,300 Z M258,323 Q289,318 307,320 Q341,298 379,312 L414,310 V328 H285Z M0,339 L95,332 Q108,328 130,335 L203,339 Z");
            Shape(dc,B("FF9780"),"M226,360 L343,356 388,361Z M103,347 L209,344 225,347Z");
            Shape(dc,B("A14D80"),"M0,340 L55,365 87,358 114,369 144,368 197,397 221,400 257,388 285,362 317,348 346,332 361,340 406,321 V420 H0Z");
            Shape(dc,B("693D78"),"M100,418 L159,404 190,407 218,392 240,390 270,367 294,360 330,325 352,328 370,350 406,372 V420 Z");
            Shape(dc,B("493366"),"M341,326 L330,357 346,352 319,379 297,390 304,397 271,414 406,414 406,358 382,364 358,336Z");
            Shape(dc,B("FF9879"),"M330,325 L352,328 346,332 343,342 338,331 322,337Z");
            Shape(dc,B("663166"),"M-1,382 L40,361 59,369 85,359 138,390 149,389 175,406 222,415 H0Z");
            dc.DrawRectangle(Fade("F99877","513169"),null,new Rect(0,414,406,110));
            Shape(dc,B("FFCC85"),"M124,416 L277,416 202,421 254,425 143,426 180,422Z M163,432 H268 L205,436Z M182,445 L254,444 231,448Z M150,454 L217,451 182,457Z");
            for(int i=0;i<48;i++)
                dc.DrawRoundedRectangle(B("70FFD991"),null,new Rect(rand.Next(399),rand.Next(417,486),rand.Next(6,51),rand.Next(1,3)),1,1);
            Shape(dc,B("393063"),"M0,368 L62,378 83,405 95,401 134,426 45,432 0,432Z M406,383 L366,381 345,404 326,401 271,425 406,430Z");
            Palm(dc,321,376,.18,true,B("393063")); Palm(dc,352,364,.21,true,B("393063"));
            Palm(dc,87,387,.14,false,B("393063"));
            Shape(dc,B("402258"),"M124,307 Q136,300 145,310 Q150,299 164,301 Q152,303 146,317 Q139,307 124,307Z M160,289 Q169,287 174,293 Q177,285 188,284 Q179,288 175,298Z M114,284 Q121,282 125,288 Q128,282 135,283 L125,292Z");
            Brush dark=B("191B3B");
            Palm(dc,29,346,.94,false,dark);
            Palm(dc,402,391,.64,true,dark);
            Shape(dc,dark,"M0,442 Q79,462 105,481 Q190,496 267,480 L312,467 344,465 406,435 V606 H0Z");
            for(int side=0; side<2; side++)
            {
                dc.PushTransform(new TranslateTransform(side==0 ? 7 : 399,528));
                dc.PushTransform(new ScaleTransform(side==0 ? 1 : -1,1));
                for(int i=0;i<10;i++)
                {
                    dc.PushTransform(new RotateTransform(-8+i*9));
                    double size=.5+rand.NextDouble()*.6;
                    dc.PushTransform(new ScaleTransform(size,size));
                    Shape(dc,B(i%2==0 ? "2E3663":"222750"),"M0,0 Q-47,-92 12,-146 Q-2,-87 10,-71 L-4,-67 12,-62 Q23,-20 0,0 Z");
                    dc.Pop(); dc.Pop();
                }
                dc.Pop(); dc.Pop();
            }
            Shape(dc,Fade("151932","101429"),"M0,468 Q67,531 195,508 Q334,479 406,504 V609 H0Z");
            for(int i=0;i<33;i++)
            {
                double x=rand.Next(406), y=rand.Next(475,549);
                dc.DrawEllipse(B("9BFFBE4F"),null,new Point(x,y),1.2,1.2);
            }
            var font=new FontFamily(new Uri(Path.GetFullPath(folder).TrimEnd(Path.DirectorySeparatorChar)+Path.DirectorySeparatorChar), "./fonts/#Luckiest Guy, Segoe UI Black");
            var face=new Typeface(font,FontStyles.Normal,FontWeights.Normal,FontStretches.Normal);
            dc.PushTransform(new RotateTransform(-5,203,145));
            Lettering(dc,"CRASH",69,308,Fade("FFF578","FF8520"),face,10);
            Lettering(dc,"TWINSANITY",157,323,Fade("FFFFFF","D5E6FF"),face,7);
            dc.Pop();
            var label=new FormattedText("C O O P   O N L I N E", CultureInfo.InvariantCulture,FlowDirection.LeftToRight,
                new Typeface("Segoe UI Black"),14,B("9CFFF2"),1.0);
            double left=(406-label.Width)/2;
            dc.DrawRoundedRectangle(B("352354"),null,new Rect(left-19,222,label.Width+38,32),16,16);
            dc.DrawText(label,new Point(left,238-label.Height/2));
            dc.Pop();
        }
        var image=new DrawingImage(scene);
        image.Freeze();
        return image;
    }
}

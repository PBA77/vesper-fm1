// SPDX-License-Identifier: GPL-3.0-only
#import <AppKit/AppKit.h>
#import <AudioToolbox/AUCocoaUIView.h>
#import <QuartzCore/QuartzCore.h>
#include "Bridge.hpp"
#include <algorithm>
#include <cmath>

static NSColor *rgb(int r, int g, int b, CGFloat alpha = 1)
{
    return [NSColor colorWithSRGBRed:r/255. green:g/255. blue:b/255. alpha:alpha];
}
static NSColor *paper() { return rgb(235,233,208); }
static NSColor *muted() { return rgb(150,169,152); }
static NSColor *brass() { return rgb(213,169,102); }
static NSColor *fern() { return rgb(183,218,122); }

static NSTextField *label(NSString *text, CGFloat size, NSColor *color)
{
    auto field = [NSTextField labelWithString:text];
    field.font = [NSFont systemFontOfSize:size weight:NSFontWeightMedium];
    field.textColor = color;
    return field;
}

static NSPoint polar(NSPoint center, CGFloat radius, CGFloat angle)
{
    CGFloat rad = angle * M_PI / 180;
    return {center.x + radius*std::cos(rad), center.y + radius*std::sin(rad)};
}
static void stroke(NSPoint a, NSPoint b, CGFloat width, NSColor *color)
{
    auto path = [NSBezierPath bezierPath];
    [path moveToPoint:a]; [path lineToPoint:b];
    path.lineWidth = width;
    path.lineCapStyle = NSLineCapStyleRound;
    [color setStroke]; [path stroke];
}
static NSBezierPath *disc(NSPoint p, CGFloat radius)
{
    return [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(p.x-radius,p.y-radius,radius*2,radius*2)];
}
static void metal(NSBezierPath *shape, NSColor *upper, NSColor *lower, CGFloat angle)
{
    [[[NSGradient alloc] initWithStartingColor:lower endingColor:upper] drawInBezierPath:shape angle:angle];
}

@interface VesperDial : NSControl
@property NSInteger maximum;
@property NSInteger initial;
@property NSColor *accent;
@end
@implementation VesperDial {
    int _position;
    NSPoint _anchor;
    double _dragValue;
}
- (BOOL)acceptsFirstResponder { return self.enabled; }
- (BOOL)isAccessibilityElement { return YES; }
- (NSString *)accessibilityRole { return NSAccessibilitySliderRole; }
- (id)accessibilityValue { return @(_position); }
- (id)accessibilityMinValue { return @0; }
- (id)accessibilityMaxValue { return @(self.maximum); }
- (BOOL)isAccessibilityValueSettable { return self.enabled; }
- (void)setAccessibilityValue:(id)value {
    if (self.enabled && [value respondsToSelector:@selector(intValue)]) [self sendPosition:[value intValue]];
}
- (BOOL)accessibilityPerformIncrement { if (!self.enabled) return NO; [self sendPosition:_position+1]; return YES; }
- (BOOL)accessibilityPerformDecrement { if (!self.enabled) return NO; [self sendPosition:_position-1]; return YES; }
- (int)intValue { return _position; }
- (void)setIntValue:(int)value
{
    value = std::clamp(value,0,int(self.maximum));
    if (_position == value) return;
    _position = value;
    self.needsDisplay = YES;
}
- (void)setEnabled:(BOOL)enabled
{
    if (self.enabled == enabled) return;
    [super setEnabled:enabled];
    self.needsDisplay = YES;
}
- (void)sendPosition:(int)value
{
    int prior = _position;
    self.intValue = value;
    if (prior != _position) [self sendAction:self.action to:self.target];
}
- (void)mouseDown:(NSEvent *)event
{
    if (!self.enabled) return;
    [self.window makeFirstResponder:self];
    if (event.clickCount == 2) { [self sendPosition:int(self.initial)]; return; }
    _anchor = event.locationInWindow;
    _dragValue = _position;
}
- (void)mouseDragged:(NSEvent *)event
{
    if (!self.enabled) return;
    NSPoint point = event.locationInWindow;
    CGFloat precision = event.modifierFlags & NSEventModifierFlagShift ? .23 : 1.15;
    _dragValue = std::clamp(_dragValue + ((point.y-_anchor.y) + (point.x-_anchor.x)*.55)*precision,
                            0.0,double(self.maximum));
    _anchor = point;
    [self sendPosition:int(std::lround(_dragValue))];
}
- (void)scrollWheel:(NSEvent *)event
{
    if (self.enabled && event.scrollingDeltaY != 0)
        [self sendPosition:_position + (event.scrollingDeltaY > 0 ? 1 : -1)];
}
- (void)keyDown:(NSEvent *)event
{
    if (!self.enabled || !event.charactersIgnoringModifiers.length) { [super keyDown:event]; return; }
    unichar key = [event.charactersIgnoringModifiers characterAtIndex:0];
    int step = (event.modifierFlags & NSEventModifierFlagShift) ? 8 : 1;
    switch (key) {
        case NSUpArrowFunctionKey: case NSRightArrowFunctionKey: [self sendPosition:_position+step]; break;
        case NSDownArrowFunctionKey: case NSLeftArrowFunctionKey: [self sendPosition:_position-step]; break;
        case NSHomeFunctionKey: [self sendPosition:0]; break;
        case NSEndFunctionKey: [self sendPosition:int(self.maximum)]; break;
        default: [super keyDown:event]; break;
    }
}
- (BOOL)becomeFirstResponder { self.needsDisplay = YES; return [super becomeFirstResponder]; }
- (BOOL)resignFirstResponder { self.needsDisplay = YES; return [super resignFirstResponder]; }
- (void)drawRect:(NSRect)dirty
{
    NSPoint c{NSMidX(self.bounds),NSMidY(self.bounds)};
    CGFloat scale = std::min(NSWidth(self.bounds),NSHeight(self.bounds))/92;
    CGFloat position = 222 - 264*_position/std::max(double(self.maximum),1.);
    [NSGraphicsContext saveGraphicsState];
    if (!self.enabled) CGContextSetAlpha(NSGraphicsContext.currentContext.CGContext,.48);

    for (unsigned i=0;i<13;++i) {
        CGFloat a = 222-22*i;
        CGFloat r = (i%3 == 0 ? 40 : 42)*scale;
        stroke(polar(c,r,a),polar(c,44*scale,a),i%3==0 ? 1.2 : .8,rgb(118,127,106));
    }
    auto ring = [NSBezierPath bezierPath];
    [ring appendBezierPathWithArcWithCenter:c radius:36.4*scale startAngle:222 endAngle:-42 clockwise:YES];
    ring.lineWidth = 3.2*scale; ring.lineCapStyle = NSLineCapStyleRound;
    [rgb(47,62,55) setStroke]; [ring stroke];
    if (_position > 0) {
        auto lit = [NSBezierPath bezierPath];
        [lit appendBezierPathWithArcWithCenter:c radius:36.4*scale startAngle:222 endAngle:position clockwise:YES];
        lit.lineWidth=2.8*scale;lit.lineCapStyle=NSLineCapStyleRound;
        [self.accent setStroke]; [lit stroke];
    }

    auto shadow = disc(NSMakePoint(c.x,c.y-2*scale),33.2*scale);
    [rgb(3,8,7) setFill]; [shadow fill];
    metal(disc(c,31.9*scale),rgb(109,120,104),rgb(30,40,35),105);
    metal(disc(c,30*scale),rgb(53,66,59),rgb(19,27,24),115);
    for (unsigned i=0;i<36;++i) {
        CGFloat a = i*10.;
        stroke(polar(c,26.8*scale,a),polar(c,30*scale,a),.75*scale,
               i%2 ? rgb(91,104,89,.63) : rgb(10,18,14,.8));
    }
    metal(disc(c,26.6*scale),rgb(89,101,88),rgb(23,35,29),113);
    metal(disc(c,25.1*scale),rgb(59,73,65),rgb(23,33,28),111);
    auto glint = [NSBezierPath bezierPath];
    [glint appendBezierPathWithArcWithCenter:c radius:24.4*scale startAngle:54 endAngle:152];
    glint.lineWidth=.85*scale;[rgb(138,148,127,.56) setStroke];[glint stroke];
    stroke(polar(c,13.4*scale,position),polar(c,23.2*scale,position),2.3*scale,self.accent);
    if (self.window.firstResponder == self) {
        auto focus = disc(c,45*scale);
        focus.lineWidth = 1.1;
        [self.accent setStroke]; [focus stroke];
    }
    [NSGraphicsContext restoreGraphicsState];
}
@end

@interface VesperScope : NSView
- (void)update:(const ScopePicture &)frames left:(int)left right:(int)right;
@end
@implementation VesperScope {
    ScopePicture _picture;
    float _peaks[2];
}
- (void)update:(const ScopePicture &)frames left:(int)left right:(int)right
{
    _picture = frames;
    _peaks[0] = std::max(left/127.f,_peaks[0]*.89f);
    _peaks[1] = std::max(right/127.f,_peaks[1]*.89f);
    self.needsDisplay = YES;
}
- (void)drawRect:(NSRect)dirty
{
    auto box = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(self.bounds,.5,.5) xRadius:9 yRadius:9];
    [rgb(4,17,14,.93) setFill]; [box fill];
    [rgb(73,98,82) setStroke]; [box stroke];
    CGFloat width = NSWidth(self.bounds);
    CGFloat baseline = 44;
    for (int i=1;i<8;i++) stroke(NSMakePoint(20+(width-40)*i/8,22),NSMakePoint(20+(width-40)*i/8,67),.65,rgb(36,65,52));
    for (int i=-1;i<=1;i++) stroke(NSMakePoint(19,baseline+18*i),NSMakePoint(width-19,baseline+18*i),.6,rgb(34,66,51));
    for (int lane=1;lane>=0;--lane) {
        auto signal = [NSBezierPath bezierPath];
        for (unsigned i=0;i<ScopeFrames;i++) {
            CGFloat x = 20 + i*(width-40)/(ScopeFrames-1);
            CGFloat y = baseline + std::clamp(_picture.frames[i][lane],-1.f,1.f)*25;
            if (!i) [signal moveToPoint:NSMakePoint(x,y)]; else [signal lineToPoint:NSMakePoint(x,y)];
        }
        signal.lineWidth = 1.1;
        [(lane ? rgb(222,178,111,.8) : rgb(171,247,153,.89)) setStroke]; [signal stroke];
        CGFloat db = 20*std::log10(std::max(.001f,_peaks[lane]));
        unsigned segments = std::clamp(int((db+55)*.32),0,17);
        for (unsigned i=0;i<17;i++) {
            [(i<segments ? (lane ? brass() : fern()) : rgb(34,57,45)) setFill];
            CGFloat seg = (width-48)/17;
            NSRectFill(NSMakeRect(26+i*seg,lane ? 8 : 14,seg-2,3));
        }
    }
    auto attr = @{NSFontAttributeName:[NSFont monospacedSystemFontOfSize:8 weight:NSFontWeightMedium],NSForegroundColorAttributeName:muted()};
    [@"L" drawAtPoint:NSMakePoint(13,11) withAttributes:attr];
    [@"R" drawAtPoint:NSMakePoint(13,5) withAttributes:attr];
}
@end

@interface VesperTIPanel : NSView
- (instancetype)initWithUnit:(AudioUnit)unit;
@end
@implementation VesperTIPanel {
    AudioUnit _unit;
    NSImage *_art;
    NSTimer *_timer;
    NSPopUpButton *_program, *_programB, *_fx;
    NSSegmentedControl *_layerEditor;
    NSSlider *_blend;
    NSTextField *_blendValue;
    NSButton *_sequencer;
    ProgramBank _bank;
    NSTextField *_connection, *_routing;
    VesperScope *_scope;
    VesperDial *_dials[Link];
    NSTextField *_captions[Link], *_values[Link];
}
- (BOOL)isFlipped { return YES; }

- (void)drawRect:(NSRect)dirty
{
    [rgb(8,19,15) setFill]; NSRectFill(dirty);
    [_art drawInRect:self.bounds fromRect:NSZeroRect operation:NSCompositingOperationSourceOver
             fraction:1 respectFlipped:YES hints:@{NSImageHintInterpolation:@(NSImageInterpolationHigh)}];
    stroke(NSMakePoint(25,164),NSMakePoint(915,164),1,rgb(170,134,80,.45));
    stroke(NSMakePoint(25,577),NSMakePoint(915,577),1,rgb(170,134,80,.45));
}

- (NSView *)card:(NSString *)heading x:(CGFloat)x y:(CGFloat)y accent:(NSColor *)accent
{
    auto card = [[NSView alloc] initWithFrame:NSMakeRect(x,y,436,188)];
    card.wantsLayer = YES;
    card.layer.cornerRadius = 11;
    card.layer.backgroundColor = rgb(15,32,26,.88).CGColor;
    card.layer.borderColor = rgb(101,119,97,.75).CGColor;
    card.layer.borderWidth = 1;
    auto title = label(heading,14,accent);
    title.font = [NSFont systemFontOfSize:14 weight:NSFontWeightSemibold];
    title.frame = NSMakeRect(17,154,396,20);
    [card addSubview:title];
    auto rail = [[NSView alloc] initWithFrame:NSMakeRect(17,147,402,1)];
    rail.wantsLayer = YES; rail.layer.backgroundColor = rgb(83,105,87,.66).CGColor;
    [card addSubview:rail];
    [self addSubview:card];
    return card;
}

- (void)addDial:(unsigned)id to:(NSView *)owner x:(CGFloat)x accent:(NSColor *)accent
{
    auto caption = label([[NSString stringWithUTF8String:parameters[id].name] uppercaseString],11,paper());
    caption.alignment = NSTextAlignmentCenter;
    caption.frame = NSMakeRect(x,121,96,18);
    [owner addSubview:caption];
    _captions[id] = caption;

    auto dial = [[VesperDial alloc] initWithFrame:NSMakeRect(x+4,29,88,87)];
    dial.maximum = parameters[id].maximum;
    dial.initial = parameters[id].initial;
    dial.accent = accent;
    dial.intValue = int(dial.initial);
    dial.tag = id;
    dial.target = self; dial.action = @selector(changed:);
    [dial setAccessibilityLabel:caption.stringValue];
    [owner addSubview:dial];
    _dials[id] = dial;

    auto value = label(@"",13,accent);
    value.font = [NSFont monospacedDigitSystemFontOfSize:13 weight:NSFontWeightSemibold];
    value.alignment = NSTextAlignmentCenter;
    value.frame = NSMakeRect(x,9,96,20);
    [owner addSubview:value];
    _values[id] = value;
}

- (instancetype)initWithUnit:(AudioUnit)unit
{
    if (!(self=[super initWithFrame:NSMakeRect(0,0,940,648)])) return nil;
    _unit = unit;
    self.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    NSString *artPath = [[NSBundle bundleForClass:self.class] pathForResource:@"faceplate" ofType:@"jpg"];
    if (artPath) _art = [[NSImage alloc] initWithContentsOfFile:artPath];

    auto title = label(@"Vesper TI",43,paper());
    title.font = [NSFont fontWithName:@"Baskerville-SemiBold" size:49] ?: [NSFont systemFontOfSize:43 weight:NSFontWeightSemibold];
    title.frame = NSMakeRect(27,11,245,58);
    [self addSubview:title];
    auto fm1 = label(@"FM-1 USB",11,brass());
    fm1.frame = NSMakeRect(276,34,120,21);
    fm1.font = [NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightSemibold];
    [self addSubview:fm1];

    for (unsigned l=0; l<2; ++l) {
        CGFloat x = 26 + 264*l;
        auto tag = label(l ? @"B" : @"A",13,brass());
        tag.frame = NSMakeRect(x,77,20,20);
        [self addSubview:tag];
        auto menu = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(x+23,73,226,26) pullsDown:NO];
        menu.tag = l ? ProgramB : Program;
        menu.target=self; menu.action=@selector(changed:);
        [menu addItemWithTitle:@"Reading FM-1…"];
        menu.enabled=NO;
        [menu setAccessibilityLabel:l ? @"Layer B preset" : @"Layer A preset"];
        [self addSubview:menu];
        if (l) _programB=menu; else _program=menu;
    }
    auto editTitle=label(@"EDIT",11,brass());
    editTitle.frame=NSMakeRect(27,124,39,19); [self addSubview:editTitle];
    _layerEditor=[NSSegmentedControl segmentedControlWithLabels:@[@"A",@"B"]
            trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(editLayer:)];
    _layerEditor.frame=NSMakeRect(65,118,92,28); _layerEditor.selectedSegment=0;
    [_layerEditor setAccessibilityLabel:@"Edit layer"]; [self addSubview:_layerEditor];
    auto blendTitle=label(@"A/B MIX",11,brass());
    blendTitle.frame=NSMakeRect(179,124,62,19); [self addSubview:blendTitle];
    _blend=[NSSlider sliderWithValue:0 minValue:0 maxValue:127 target:self action:@selector(changed:)];
    _blend.frame=NSMakeRect(237,119,183,26); _blend.tag=LayerMix; _blend.continuous=YES;
    [_blend setAccessibilityLabel:@"Layer A/B mix"]; [self addSubview:_blend];
    _blendValue=label(@"",11,paper()); _blendValue.frame=NSMakeRect(426,124,83,19);
    [self addSubview:_blendValue];
    _fx = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(561,117,166,28) pullsDown:NO];
    for (auto effect : effects) [_fx addItemWithTitle:[NSString stringWithUTF8String:effect]];
    _fx.tag = OutputFX; _fx.target = self; _fx.action = @selector(changed:);
    [_fx setAccessibilityLabel:@"Output FX"]; [self addSubview:_fx];
    _sequencer = [NSButton checkboxWithTitle:@"FM-1 Sequencer" target:self action:@selector(changed:)];
    _sequencer.tag = Sequencer; _sequencer.frame = NSMakeRect(751,119,165,24);
    [self addSubview:_sequencer];

    auto usb = label(@"USB RETURN",10,brass());
    usb.font = [NSFont monospacedSystemFontOfSize:10 weight:NSFontWeightSemibold];
    usb.frame = NSMakeRect(574,12,100,16); [self addSubview:usb];
    _scope = [[VesperScope alloc] initWithFrame:NSMakeRect(574,31,340,67)];
    [_scope setAccessibilityLabel:@"USB stereo oscilloscope"];
    [self addSubview:_scope];

    const char *heads[] = {"Texture","Resonators","Envelope","Output FX"};
    NSColor *accents[] = {fern(),rgb(131,199,173),rgb(197,192,132),brass()};
    unsigned first[] = {FM,Tune,Attack,Mix};
    for (unsigned group=0;group<4;group++) {
        auto panel = [self card:[NSString stringWithUTF8String:heads[group]]
                              x:24+456*(group%2) y:177+200*(group/2) accent:accents[group]];
        for (unsigned i=0;i<4;i++) [self addDial:first[group]+i to:panel x:20+100*i accent:accents[group]];
    }

    _connection = label(@"Looking for Vesper FM-1",13,muted());
    _connection.frame = NSMakeRect(27,591,560,20);
    [self addSubview:_connection];
    _routing = label(@"Stereo hardware return",11,muted());
    _routing.frame = NSMakeRect(27,614,595,17);
    [self addSubview:_routing];
    auto titleLevel = label(@"RETURN LEVEL",11,brass());
    titleLevel.alignment = NSTextAlignmentRight;
    titleLevel.frame = NSMakeRect(704,601,104,20);
    [self addSubview:titleLevel];
    auto dial = [[VesperDial alloc] initWithFrame:NSMakeRect(818,585,51,51)];
    dial.maximum = parameters[ReturnLevel].maximum;
    dial.initial = parameters[ReturnLevel].initial;
    dial.intValue = int(dial.initial);
    dial.accent = brass();
    dial.tag = ReturnLevel; dial.target = self; dial.action = @selector(changed:);
    [dial setAccessibilityLabel:@"USB Return Level"]; [self addSubview:dial];
    _dials[ReturnLevel] = dial;
    _values[ReturnLevel] = label(@"",13,paper());
    _values[ReturnLevel].font = [NSFont monospacedDigitSystemFontOfSize:13 weight:NSFontWeightSemibold];
    _values[ReturnLevel].frame = NSMakeRect(869,601,55,20);
    [self addSubview:_values[ReturnLevel]];
    [self refresh];
    return self;
}

- (void)viewDidMoveToWindow
{
    [super viewDidMoveToWindow];
    [_timer invalidate]; _timer=nil;
    if (self.window) {
        __weak VesperTIPanel *view=self;
        _timer=[NSTimer timerWithTimeInterval:.095 repeats:YES block:^(NSTimer *timer){[view refresh];}];
        [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
    }
}
- (void)dealloc { [_timer invalidate]; }

- (int)value:(unsigned)id
{
    AudioUnitParameterValue value=parameters[id].initial;
    AudioUnitGetParameter(_unit,id,kAudioUnitScope_Global,0,&value);
    return int(std::lround(value));
}

- (void)editLayer:(id)sender
{
    [self refresh];
}

- (void)changed:(NSControl *)control
{
    unsigned id=unsigned(control.tag);
    AudioUnitParameter parameter{_unit,id,kAudioUnitScope_Global,0};
    float value=id==Program || id==ProgramB || id==OutputFX ? (float)[(NSPopUpButton *)control indexOfSelectedItem]
        : id==Sequencer ? ([(NSButton *)control state]==NSControlStateValueOn) : float(control.intValue);
    AUParameterSet(nullptr,(__bridge void *)self,&parameter,value,0);
    [self refresh];
}

- (void)refresh
{
    int link = [self value:Link];
    NSArray<NSString *> *states = @[@"Looking for Vesper FM-1", @"MIDI connected · waiting for USB", @"MIDI + USB stereo connected",
        @"Vesper TI is active on another track", @"MIDI connected · USB audio unavailable", @"Allow input in Vesper TI Audio",
        @"MIDI connected · Logic Side Chain"];
    _connection.stringValue=states[std::clamp(link,0,int(HostOnline))];
    _connection.textColor=link==Online || link==HostOnline ? fern() : muted();
    _routing.stringValue=link==HostOnline ? @"Stereo from Logic Side Chain" : @"Stereo hardware return";
    ProgramBank bank{};
    UInt32 bankSize = sizeof bank;
    if (!AudioUnitGetProperty(_unit, ProgramBankProperty, kAudioUnitScope_Global, 0, &bank, &bankSize)
        && bank.count && bank.count <= MaxPrograms && memcmp(&_bank, &bank, sizeof bank)) {
        _bank = bank;
        [_program removeAllItems]; [_programB removeAllItems];
        for (unsigned i=0; i<bank.count; ++i) {
            NSString *title = bank.names[i][0] ? [NSString stringWithUTF8String:bank.names[i]] : nil;
            NSString *name=title ?: [NSString stringWithFormat:@"Program %02u",i+1];
            [_program addItemWithTitle:name]; [_programB addItemWithTitle:name];
        }
    }
    _program.enabled=_programB.enabled=_bank.count>0 && link!=Searching && link!=InUse;
    [_programB selectItemAtIndex:std::clamp([self value:ProgramB],0,int(_programB.numberOfItems)-1)];
    int blend=[self value:LayerMix];
    _blend.intValue=blend;
    int bPercent=(100*blend+63)/127;
    _blendValue.stringValue=[NSString stringWithFormat:@"%d / %d",100-bPercent,bPercent];
    [_program selectItemAtIndex:std::clamp([self value:Program],0,int(_program.numberOfItems)-1)];
    int mode=std::clamp([self value:OutputFX],0,3);
    [_fx selectItemAtIndex:mode];
    _sequencer.state=[self value:Sequencer] ? NSControlStateValueOn : NSControlStateValueOff;
    static const char *fxLabels[4][4]={{"MIX","TIME","REGEN","DETAIL"},{"MIX","SPEED","REGEN","WEAR"},
        {"MIX","TIME","DAMP","DRIFT"},{"MIX","GRID","REGEN","CHOP"}};
    for(unsigned i=0;i<Link;++i) {
        if(!_dials[i])continue;
        unsigned parameter = _layerEditor.selectedSegment==1 && i>=FM && i<=Excite ? FmB+i-FM : i;
        _dials[i].tag=parameter;
        _dials[i].initial=parameters[parameter].initial;
        int value=[self value:parameter];
        _dials[i].intValue=value;
        if(i>=Mix && i<=Detail) {
            _captions[i].stringValue=[NSString stringWithUTF8String:fxLabels[mode][i-Mix]];
            [_dials[i] setAccessibilityLabel:_captions[i].stringValue];
            _dials[i].enabled=mode!=0;
        }
        if(i==Time && mode==1) {
            double speed=value<64 ? .5+value*.5/64 : 1+(value-64)/63.0;
            _values[i].stringValue=[NSString stringWithFormat:@"%.2f×",speed];
        } else if (i==Time && mode==3) {
            NSArray *grids=@[@"1/64",@"1/32",@"3/64",@"1/16",@"5/64",@"3/32",@"7/64",@"1/8"];
            _values[i].stringValue=grids[std::clamp(value,0,127)/16];
        } else if (i==ReturnLevel) _values[i].stringValue=[NSString stringWithFormat:@"%d%%",value];
        else _values[i].stringValue=[NSString stringWithFormat:@"%02d",value];
    }
    ScopePicture picture{};
    UInt32 size=sizeof picture;
    AudioUnitGetProperty(_unit,ScopeProperty,kAudioUnitScope_Global,0,&picture,&size);
    [_scope update:picture left:[self value:MeterL] right:[self value:MeterR]];
}
@end

@interface VesperTIFactoryView : NSObject<AUCocoaUIBase>
@end
@implementation VesperTIFactoryView
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Vesper TI"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)unit withSize:(NSSize)size {
    return [[VesperTIPanel alloc] initWithUnit:unit];
}
@end

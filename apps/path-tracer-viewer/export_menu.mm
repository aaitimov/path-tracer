// The macOS File menu with "Export Image..." (export_menu.h). Objective-C++, with ARC.
#include "export_menu.h"

#import <AppKit/AppKit.h>

@interface PTExportMenuTarget : NSObject
@property(nonatomic) Uint32 eventType;
@property(nonatomic) Sint32 code;
- (void)exportImage:(id)sender;
@end

@implementation PTExportMenuTarget
- (void)exportImage:(id)sender
{
	(void)sender;
	SDL_Event event;
	SDL_zero(event);
	event.type = self.eventType;
	event.user.code = self.code;
	SDL_PushEvent(&event);
}
@end

void installExportMenu(Uint32 eventType, Sint32 code)
{
	// A menu item holds its target weakly: keep it alive for the program's life.
	static PTExportMenuTarget *target = nil;
	if (target != nil)
	{
		return;
	}
	NSMenu *bar = [NSApp mainMenu];
	if (bar == nil)
	{
		return;
	}
	target = [[PTExportMenuTarget alloc] init];
	target.eventType = eventType;
	target.code = code;

	NSMenu *file = [[NSMenu alloc] initWithTitle:@"File"];
	NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:@"Export Image\u2026"
												  action:@selector(exportImage:)
										   keyEquivalent:@"s"]; // Cmd+S
	item.target = target;
	[file addItem:item];
	NSMenuItem *fileItem = [[NSMenuItem alloc] initWithTitle:@"File" action:nil keyEquivalent:@""];
	fileItem.submenu = file;
	// After the application menu, where macOS expects File.
	[bar insertItem:fileItem atIndex:MIN(static_cast<NSInteger>(1), bar.numberOfItems)];
}

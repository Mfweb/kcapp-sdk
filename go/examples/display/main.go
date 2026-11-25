// Copyright (c) 2026 Mfweb
// SPDX-License-Identifier: MIT

// The panel starts with three RGB565 stripes. Turn a knob or press a key
// to see the event and machine information. ENTER then exits to the app list.
package main

import (
	"kc908.dev/kcapp"
	"strconv"
)

var tile kcapp.PixelPacket
var title = "Go display / input\n"

func main() {
	var info kcapp.Info
	var start, now uint32
	if kcapp.ReadInfo(&info) != 16 || kcapp.ReadMillis(&start) != 4 || kcapp.Screen(1) != 0 {
		return
	}
	for i, color := range [...]uint16{0xf800, 0x07e0, 0x001f} {
		tile.Rect = kcapp.Rect{X: uint16(32 + i*80), Y: 48, W: 80, H: 80}
		for j := 0; j < 80*80; j++ {
			tile.Data[j] = color
		}
		if kcapp.Pixels(&tile) != 0 {
			return
		}
	}
	for {
		var event kcapp.Key
		if kcapp.ReadKey(&event) != 8 {
			continue
		}
		kcapp.Screen(0)
		kcapp.ReadMillis(&now)
		kcapp.Console(title + "ABI " + strconv.Itoa(int(info.ABI)) + "  " + strconv.Itoa(int(info.Width)) + " x " + strconv.Itoa(int(info.Height)) + "  board " + strconv.Itoa(int(info.Board)) + "\n")
		kcapp.Console("key " + strconv.FormatUint(uint64(event.Code), 16) + "  delta " + strconv.Itoa(int(event.Delta)) + "  elapsed " + strconv.FormatUint(uint64(now-start), 10) + " ms\nENTER exits\n")
		if event.Code == 0x801f {
			kcapp.Exit()
		}
	}
}

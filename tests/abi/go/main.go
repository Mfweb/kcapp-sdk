package main

import k "kc908.dev/kcapp"

var f k.FFTFrame
var q k.IQFrame
var a k.AudioFrame
var p k.PixelPacket

func main() {
	var info k.Info
	var key k.Key
	var ms uint32
	var rows [2]k.Aircraft
	var fix k.Fix
	var text [8]byte
	rx := k.RX{Center: 5500000000, Span: 100000, Port: 2, Demod: 1, Lowpass: 7000, RBW: 2000, Bandwidth: 12000}
	p.Rect = k.Rect{X: 3, Y: 5, W: 2, H: 1}
	p.Data[0] = 0xf800
	p.Data[1] = 31
	if k.ReadInfo(&info) != 16 || info.Board != 6 || k.ReadMillis(&ms) != 4 || ms != 0xfffffff1 ||
		k.ReadKey(&key) != 8 || key.Delta != -3 || k.Console("SDK ✓") != 0 || k.Screen(1) != 0 ||
		k.Pixels(&p) != 0 || k.Configure(&rx) != 0 || k.Stop() != 0 || k.ReadFFT(&f) != 28 || f.Bins[0] != -73.5 ||
		k.ReadIQ(&q) != 32 || k.WaitIQ(&q) != 32 || q.Samples[0][1] != -1234567 || k.ReadAudio(&a) != 28 || a.Samples[0] != 0.5 ||
		k.ReadADSB(rows[:]) != 16 || rows[0].LongitudeE5 != -123456 || k.ReadGPS(&fix) != 16 || fix.PDOPCenti != 321 ||
		k.DemodText(text[:]) != 1 || text[0] != 'D' {
		panic("SDK layout")
	}
	var st k.SourceStatus
	var fm k.FMData
	fm.Information[0] = 'A'
	pcm := []float32{0.25}
	if k.ConfigureSource(&k.Source{Hz: 5000000000, DBm: -80}) != 0 || k.ReadSourceStatus(&st) != 32 ||
		st.Flags != 5 || k.SourceOutput(1) != 0 || k.SourceStop() != 0 || k.SourceIQSlice(&k.Slice{EndCS: 50}) != 0 ||
		k.SourceFMData(&fm) != 0 || k.SoundOpen(k.BoardMic) != 0 || k.SpeakerWrite(pcm) != 0 || k.MicRead(pcm) != 4 ||
		pcm[0] != -0.125 || k.SoundClose() != 0 || k.SoundDrain() != 0 {
		panic("instrument ABI")
	}
	var iqFile k.IQFile
	var fmFile k.FMFile
	iqFile.Asset[0] = 'A'
	fmFile.Asset[0] = 'B'
	if k.SourceIQFile(&iqFile) != 0 || k.SourceFMFile(&fmFile) != 0 {
		panic("asset ABI")
	}
	k.Exit()
}

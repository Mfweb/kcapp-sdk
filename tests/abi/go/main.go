// Copyright (c) 2026 Mfweb
// SPDX-License-Identifier: MIT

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
	var sen k.Sensors
	var wt k.WallTime
	var entries [2]k.StoreEntry
	var wpkt k.StoreWritePacket
	copy(wpkt.Header.Name[:], "cfg.bin")
	wpkt.Header.Size = 3
	wpkt.Header.Flags = k.StoreWriteTrunc
	copy(wpkt.Data[:], "OK!")
	var rbuf [64]byte
	if k.ReadSensors(&sen) != 72 || sen.Flags != 9 || sen.HeadingDeg != 180.5 || sen.PressurePa != 101325.0 ||
		k.ReadWallTime(&wt) != 24 || wt.UnixSec != 1764000000 || wt.TZOffsetSec != 28800 ||
		k.StoreList(entries[:]) != 56 || entries[0].Size != 3 ||
		k.StoreWrite(&wpkt) != 0 ||
		k.StoreRead(rbuf[:], "cfg.bin", 0, 16) != 3 || rbuf[0] != 'O' || rbuf[2] != '!' ||
		k.StoreDelete("cfg.bin") != 0 {
		panic("store/sensor/time ABI")
	}
	var drmSt k.DRMStatus
	var drmSvcs [2]k.DRMService
	var drmTxt k.DRMText
	drmCfg := k.DRMConfig{
		Mask:         k.DRMCfgService | k.DRMCfgProfile | k.DRMCfgStereo | k.DRMCfgIQInvert,
		ServiceIndex: 1,
		ProfileMode:  k.DRMProfile30_20K,
		StereoEnable: 1,
		IQMode:       k.DRMIQInvert,
	}
	if k.ReadDRMStatus(&drmSt) != 88 || drmSt.State != 3 || drmSt.LockFlags != 63 ||
		drmSt.SNRdBx10 != 195 || drmSt.CFOHzx10 != -125 || drmSt.TunedHz != 9650000 ||
		k.ReadDRMServices(drmSvcs[:]) != 52 || drmSvcs[0].ServiceID != 0x123456 ||
		drmSvcs[0].Bitrate100bps != 212 || drmSvcs[0].Label[0] != 'C' ||
		k.ReadDRMText(&drmTxt) != 140 || drmTxt.TextRev != 4 || drmTxt.Flags != 1 ||
		drmTxt.Text[0] != 'D' || k.DRMConfigure(&drmCfg) != 0 {
		panic("DRM ABI")
	}
	var caps k.Caps
	var txiq k.TxIQPacket
	txiq.Header = k.TxIQHeader{SampleRateHz: 250000, Count: 2, Flags: k.TxIQFlagLoop | k.TxIQFlagReset}
	txiq.Samples[0] = [2]int16{16384, -8192}
	txiq.Samples[1] = [2]int16{-16384, 8192}
	if k.ReadCaps(&caps) != 96 || caps.RxPortMask != 3 || caps.TxPortMask != 3 ||
		caps.Flags != 31 || caps.TxIQMaxSamples != 4096 ||
		caps.RxMaxHz[1] != 18600000000 || caps.DualTxMinHz != 1000000001 ||
		caps.DualTxMaxHz != 6000000000 || k.TxIQWrite(&txiq) != 2 {
		panic("caps/tx_iq ABI")
	}
	var mc k.ModemCaps
	var batch k.ModemBatch
	cfg := k.ModemRx{Mode: k.Modem4FSK, Baud: 5000, Low: -20, High: 600}
	if k.ReadModemCaps(&mc) != 16 || mc.ClockHz != 40000000 || k.ModemConfigure(&cfg) != 0 ||
		k.ModemRead(&batch) != 36 || batch.Header.Count != 2 || batch.Words[0] != 0 ||
		batch.Words[1] != 0x80000001 || k.ModemLoad([]uint32{0, 0xffffffff}) != 0 || k.ModemLoad(nil) != -22 {
		panic("modem ABI")
	}
	var ks k.KeyState
	if k.KeyConfig(k.KeyCfgRelease) != 0 || k.ReadKeyState(&ks) != 24 ||
		!ks.IsHeld(0x8004) || !ks.IsHeld(k.KeyCodePTT) || ks.PTT != 1 || ks.Flags != k.KeyCfgRelease {
		panic("key config/state ABI")
	}
	k.Exit()
}

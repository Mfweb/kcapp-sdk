// Copyright (c) 2026 Mfweb
// SPDX-License-Identifier: MIT

// Package kcapp provides the KC908 ABI 1 for TinyGo wasm-unknown applications.
// Status is a byte count, zero on successful controls, or a negative errno.
package kcapp

import "unsafe"

//go:wasmimport kc call
func host(op int32, addr unsafe.Pointer, size uint32) int32

const (
	Width     = 800
	Height    = 454
	PacketMax = 32768
	Again     = -11
)

type Info struct{ ABI, Width, Height, Board uint32 }
type Key struct {
	Code  uint32
	Delta int32
}
type RX struct {
	Center                                     uint64
	Span, Port, Demod, Lowpass, RBW, Bandwidth uint32
}
type Rect struct{ X, Y, W, H uint16 }
type Block struct {
	Sequence, Rate, Mode, Count uint32
	Center                      uint64
}
type Spectrum struct {
	Sequence, Count uint32
	FirstHz, LastHz int64
}
type Aircraft struct {
	ICAO, Flags             uint32
	LatitudeE5, LongitudeE5 int32
}
type Fix struct {
	LatitudeE7, LongitudeE7, MSLcm int32
	PDOPCenti                      uint16
	Used, Flags                    uint8
}
type FFTFrame struct {
	Header Spectrum
	Bins   [4096]float32
}
type IQFrame struct {
	Header  Block
	Samples [2000][2]int32
}
type AudioFrame struct {
	Header  Block
	Samples [2000]float32
}
type PixelPacket struct {
	Rect Rect
	Data [(PacketMax - 8) / 2]uint16
}

func fixed[T any](op int32, p *T) int32 {
	if p == nil {
		return -22
	}
	return host(op, unsafe.Pointer(p), uint32(unsafe.Sizeof(*p)))
}
func bytesCall(op int32, b []byte) int32 {
	return host(op, unsafe.Pointer(unsafe.SliceData(b)), uint32(len(b)))
}
func ReadInfo(out *Info) int32        { return fixed(1, out) }
func ReadMillis(out *uint32) int32    { return fixed(2, out) }
func ReadKey(out *Key) int32          { return fixed(3, out) }
func ReadFFT(out *FFTFrame) int32     { return fixed(9, out) }
func ReadIQ(out *IQFrame) int32       { return fixed(10, out) }
func WaitIQ(out *IQFrame) int32       { return fixed(27, out) }
func ReadAudio(out *AudioFrame) int32 { return fixed(11, out) }
func ReadGPS(out *Fix) int32          { return fixed(13, out) }
func Console(text string) int32 {
	return host(4, unsafe.Pointer(unsafe.StringData(text)), uint32(len(text)))
}
func Screen(mode uint32) int32 { return fixed(5, &mode) }
func Pixels(p *PixelPacket) int32 {
	if p == nil {
		return -22
	}
	n := uint32(p.Rect.W) * uint32(p.Rect.H)
	if n > uint32(len(p.Data)) {
		return -22
	}
	return host(6, unsafe.Pointer(p), 8+2*n)
}
func Configure(rx *RX) int32 { return fixed(7, rx) }
func Stop() int32            { return host(8, nil, 0) }
func ReadADSB(out []Aircraft) int32 {
	if len(out) > PacketMax/16 {
		return -22
	}
	return host(12, unsafe.Pointer(unsafe.SliceData(out)), uint32(len(out))*16)
}

type Source struct {
	Hz                                         uint64
	DBm                                        int32
	Port, Modulation, ToneHz, ModValue, IQSwap uint32
}
type SourceStatus struct {
	Hz                                          uint64
	DBm, MaxDBm                                 int32
	Flags, Modulation, LoadPercent, PlayPercent uint32
}
type Slice struct{ StartCS, EndCS uint32 }
type IQFile struct {
	Slice Slice
	Asset [48]byte
}
type FMFile struct {
	FM    FMData
	Asset [48]byte
}

func SourceIQFile(s *IQFile) int32 { return fixed(20, s) }
func SourceFMFile(f *FMFile) int32 { return fixed(21, f) }

type FMData struct {
	Source, Deviation, GainPercent, Bitrate, SSTVMode uint32
	Callsign, Destination                             [16]byte
	Path                                              [80]byte
	Information                                       [257]byte
	Reserved                                          [3]byte
}

const (
	Speaker   = 1
	BoardMic  = 2
	HandMic   = 3
	SoundRate = 32000
)

func ConfigureSource(s *Source) int32        { return fixed(16, s) }
func ReadSourceStatus(s *SourceStatus) int32 { return fixed(17, s) }
func SourceOutput(on uint32) int32           { return fixed(18, &on) }
func SourceStop() int32                      { return host(19, nil, 0) }
func SourceIQSlice(s *Slice) int32           { return fixed(20, s) }
func SourceFMData(f *FMData) int32           { return fixed(21, f) }
func SoundOpen(mode uint32) int32            { return fixed(22, &mode) }
func samples(op int32, p []float32) int32 {
	if len(p) == 0 || len(p) > 2000 {
		return -22
	}
	return host(op, unsafe.Pointer(unsafe.SliceData(p)), uint32(len(p))*4)
}
func SpeakerWrite(p []float32) int32 { return samples(23, p) }
func MicRead(p []float32) int32      { return samples(24, p) }
func SoundClose() int32              { return host(25, nil, 0) }
func SoundDrain() int32              { return host(26, nil, 0) }
func DemodText(out []byte) int32     { return bytesCall(15, out) }

const (
	SensorHeading = 1
	SensorTilt    = 2
	SensorMag     = 4
	SensorEnv     = 8
	SensorThermal = 16

	TimeValid     = 1
	TimeTZValid   = 2
	TimeGPSLocked = 4

	StoreNameMax    = 48
	StoreMaxFiles   = 32
	StoreFileMax    = 262144
	StoreQuotaMax   = 2097152
	StoreChunkMax   = 16384
	StoreWriteTrunc = 1
	StoreWriteAppend = 2
)

type Sensors struct {
	Flags, AttitudeAgeMs, EnvAgeMs, Reserved                    uint32
	HeadingDeg, PitchDeg, RollDeg                               float32
	PressurePa, AltitudeM, EnvTempC, CPUTempC, RFICTempC        float32
	AccelG                                                      [3]float32
	MagUT                                                       [3]float32
}
type WallTime struct {
	UnixSec     int64
	Nsec        uint32
	TZOffsetSec int32
	Flags       uint32
	Reserved    uint32
}
type StoreEntry struct {
	Name     [StoreNameMax]byte
	Size     uint32
	MtimeSec uint32
}
type StoreReadRequest struct {
	Name     [StoreNameMax]byte
	Offset   uint32
	MaxBytes uint32
}
type StoreWriteHeader struct {
	Name     [StoreNameMax]byte
	Offset   uint32
	Size     uint32
	Flags    uint32
	Reserved uint32
}
type StoreWritePacket struct {
	Header StoreWriteHeader
	Data   [StoreChunkMax]byte
}

func ReadSensors(out *Sensors) int32   { return fixed(28, out) }
func ReadWallTime(out *WallTime) int32 { return fixed(29, out) }
func StoreList(out []StoreEntry) int32 {
	if len(out) > StoreMaxFiles {
		return -22
	}
	return host(30, unsafe.Pointer(unsafe.SliceData(out)), uint32(len(out))*uint32(unsafe.Sizeof(StoreEntry{})))
}
func StoreRead(buf []byte, name string, offset, maxBytes uint32) int32 {
	if len(name) == 0 || len(name) >= StoreNameMax || maxBytes > StoreChunkMax {
		return -22
	}
	reqSize := uint32(unsafe.Sizeof(StoreReadRequest{}))
	capBytes := maxBytes
	if capBytes < reqSize {
		capBytes = reqSize
	}
	if uint32(len(buf)) < capBytes {
		return -22
	}
	req := StoreReadRequest{Offset: offset, MaxBytes: maxBytes}
	copy(req.Name[:], name)
	*(*StoreReadRequest)(unsafe.Pointer(unsafe.SliceData(buf))) = req
	return host(31, unsafe.Pointer(unsafe.SliceData(buf)), capBytes)
}
func StoreWrite(p *StoreWritePacket) int32 {
	if p == nil || p.Header.Size > StoreChunkMax {
		return -22
	}
	return host(32, unsafe.Pointer(p), uint32(unsafe.Sizeof(p.Header))+p.Header.Size)
}
func StoreDelete(name string) int32 {
	if len(name) == 0 || len(name) >= StoreNameMax {
		return -22
	}
	var buf [StoreNameMax]byte
	copy(buf[:], name)
	return host(33, unsafe.Pointer(&buf[0]), StoreNameMax)
}
func Exit()                          { host(14, nil, 0); panic("KC_EXIT returned") }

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

	KeyMaskEvent  = 0xf000
	KeyMaskCode   = 0x00ff
	KeyEvPress    = 0x8000
	KeyEvLong     = 0x4000
	KeyEvRepeat   = 0x2000
	KeyEvRelease  = 0x1000
	KeyCodePTT    = 0x0044
	KeyCfgRelease = 1
)

type Info struct{ ABI, Width, Height, Board uint32 }
type Key struct {
	Code  uint32
	Delta int32
}
type KeyState struct {
	HeldLo, HeldHi uint64
	PTT, Flags     uint32
}

func (s *KeyState) IsHeld(code uint32) bool {
	if s == nil {
		return false
	}
	base := code & KeyMaskCode
	if base == 0 || base >= 128 {
		return false
	}
	if base < 64 {
		return (s.HeldLo>>base)&1 != 0
	}
	return (s.HeldHi>>(base-64))&1 != 0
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
type DualIQFrame struct {
	Header  Block
	Samples [1000][4]int32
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
func ReadInfo(out *Info) int32          { return fixed(1, out) }
func ReadMillis(out *uint32) int32      { return fixed(2, out) }
func ReadKey(out *Key) int32            { return fixed(3, out) }
func KeyConfig(flags uint32) int32      { return fixed(50, &flags) }
func ReadKeyState(out *KeyState) int32  { return fixed(51, out) }
func ReadFFT(out *FFTFrame) int32       { return fixed(9, out) }
func ReadIQ(out *IQFrame) int32         { return fixed(10, out) }
func WaitIQ(out *IQFrame) int32         { return fixed(27, out) }
func ReadDualIQ(out *DualIQFrame) int32 { return fixed(10, out) }
func WaitDualIQ(out *DualIQFrame) int32 { return fixed(27, out) }
func ReadAudio(out *AudioFrame) int32   { return fixed(11, out) }
func ReadGPS(out *Fix) int32            { return fixed(13, out) }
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

	StoreNameMax     = 48
	StoreMaxFiles    = 32
	StoreFileMax     = 262144
	StoreQuotaMax    = 2097152
	StoreChunkMax    = 16384
	StoreWriteTrunc  = 1
	StoreWriteAppend = 2

	DemodDRM         = 19
	DRMMaxServices   = 4
	DRMLabelMax      = 40
	DRMTextMax       = 132
	DRMActiveNone    = 0xff
	DRMSNRInvalid    = -32768
	DRMLockTime      = 1
	DRMLockFrame     = 2
	DRMLockFAC       = 4
	DRMLockSDC       = 8
	DRMLockMSC       = 16
	DRMLockAudio     = 32
	DRMLockMutedCRC  = 64
	DRMLockOverload  = 128
	DRMProfileAuto   = 0
	DRMProfile30_10K = 1
	DRMProfile30_20K = 2
	DRMProfileP_100K = 3
	DRMIQAuto        = 0
	DRMIQNormal      = 1
	DRMIQInvert      = 2
	DRMSvcAudio      = 1
	DRMSvcData       = 2
	DRMSvcHasText    = 4
	DRMSvcStereo     = 8
	DRMTextValid     = 1
	DRMCfgService    = 1
	DRMCfgProfile    = 2
	DRMCfgStereo     = 4
	DRMCfgIQInvert   = 8
	DRMCfgReset      = 16

	PortP1   = 1
	PortP2   = 2
	PortBoth = 3

	ModCW     = 0
	ModAM     = 1
	ModFM     = 2
	ModPM     = 3
	ModIQFile = 4
	ModTxIQ   = 5

	SrcReady      = 1
	SrcBusy       = 2
	SrcOutput     = 4
	SrcIQLoaded   = 8
	SrcCalibrated = 16
	SrcError      = 32
	SrcDuplex     = 64
	SrcDualPort   = 128

	CapDuplex        = 1
	CapDualRX        = 2
	CapDualTX        = 4
	CapBidirectional = 8
	CapTxIQ          = 16
	CapHWGPSBlocksP1 = 32
	CapSharedLowLO   = 64

	TxIQMinRate    = 10000
	TxIQMaxRate    = 2500000
	TxIQMaxSamples = 4096
	TxIQFlagLoop   = 1
	TxIQFlagReset  = 2
)

type Sensors struct {
	Flags, AttitudeAgeMs, EnvAgeMs, Reserved             uint32
	HeadingDeg, PitchDeg, RollDeg                        float32
	PressurePa, AltitudeM, EnvTempC, CPUTempC, RFICTempC float32
	AccelG                                               [3]float32
	MagUT                                                [3]float32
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
type DRMStatus struct {
	State, LockFlags, RobustnessMode, SpectrumOcc  uint8
	Interleaver, SDCQAM, MSCQAM, ProtectionA       uint8
	ProtectionB, ProfileMode, ServiceCount, Active uint8
	AudioCodec, AudioChannels, Stereo, IQInvert    uint8
	AudioRateHz, AudioBitrate100bps                uint16
	SNRdBx10, DopplerHzx10                         int16
	CFOHzx10, SROPPMx10                            int32
	IQSampleRateHz, ServicesRev, TextRev           uint32
	FACOk, FACErr, SDCOk, SDCErr, MSCOk, MSCErr    uint32
	AudioFramesOk, AudioUnderruns, IQOverruns      uint32
	TunedHz                                        uint64
}
type DRMService struct {
	ServiceID                   uint32
	Flags, Codec, Language, PTY uint8
	Bitrate100bps, Reserved     uint16
	Label                       [DRMLabelMax]byte
}
type DRMText struct {
	TextRev             uint32
	ServiceIndex, Flags uint8
	Reserved            [2]byte
	Text                [DRMTextMax]byte
}
type DRMConfig struct {
	Mask                                            uint32
	ServiceIndex, ProfileMode, StereoEnable, IQMode uint8
}
type Caps struct {
	RxPortMask, TxPortMask, Flags, TxIQMaxSamples uint32
	RxMinHz, RxMaxHz                              [2]uint64
	TxMinHz, TxMaxHz                              [2]uint64
	DualTxMinHz, DualTxMaxHz                      uint64
}
type TxIQHeader struct {
	SampleRateHz, Count, Flags, Reserved uint32
}
type TxIQPacket struct {
	Header  TxIQHeader
	Samples [TxIQMaxSamples][2]int16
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
func ReadDRMStatus(out *DRMStatus) int32 { return fixed(34, out) }
func ReadDRMServices(out []DRMService) int32 {
	if len(out) > DRMMaxServices {
		return -22
	}
	return host(35, unsafe.Pointer(unsafe.SliceData(out)), uint32(len(out))*uint32(unsafe.Sizeof(DRMService{})))
}
func ReadDRMText(out *DRMText) int32    { return fixed(36, out) }
func DRMConfigure(cfg *DRMConfig) int32 { return fixed(37, cfg) }
func ReadCaps(out *Caps) int32          { return fixed(38, out) }
func TxIQWrite(p *TxIQPacket) int32 {
	if p == nil || p.Header.Count > TxIQMaxSamples {
		return -22
	}
	return host(39, unsafe.Pointer(p), uint32(unsafe.Sizeof(p.Header))+p.Header.Count*4)
}

const (
	ModBPSK       = 6
	ModDBPSK      = 7
	ModemWeak     = 1
	ModemMaxWords = 256
)
const (
	ModemOff = iota
	ModemOOK
	Modem2FSK
	Modem4FSK
	ModemDBPSK
	ModemDQPSK
	ModemBPSK
	ModemQPSK
)

type ModemCaps struct{ Version, ClockHz, RxMask, TxMask uint32 }
type ModemRx struct {
	Mode, Baud, Flags uint32
	Low               int32
	High              uint32
}
type ModemHeader struct{ Mode, Baud, Count, FIFOLost, IngressLost, SoftwareLost, Epoch uint32 }
type ModemBatch struct {
	Header ModemHeader
	Words  [ModemMaxWords]uint32
}

func ReadModemCaps(out *ModemCaps) int32 { return fixed(40, out) }
func ModemConfigure(cfg *ModemRx) int32  { return fixed(41, cfg) }
func ModemRead(out *ModemBatch) int32    { return fixed(42, out) }
func ModemLoad(words []uint32) int32 {
	if len(words) == 0 || len(words) > ModemMaxWords {
		return -22
	}
	return host(43, unsafe.Pointer(&words[0]), uint32(len(words))*4)
}

const (
	DemodCatAnalog    = 0
	DemodCatVoice     = 1
	DemodCatBroadcast = 2
	DemodCatNav       = 3

	DemodFlagRunning     = 1
	DemodFlagDemodOff    = 2
	DemodFlagMuted       = 4
	DemodFlagOverlayOpen = 8
	DemodFlagSignalValid = 16
	DemodFlagTxDisabled  = 32

	DemodCfgBandwidth = 1
	DemodCfgSource    = 2
	DemodCfgStatus    = 4
	DemodCfgBwDisplay = 8
	DemodStatusMax    = 96

	MenuTargetModu  = 0
	MenuTargetAF    = 1
	MenuMaxItems    = 8
	MenuMaxOptions  = 12
	MenuLabelMax    = 24
	MenuValueMax    = 20
	MenuItemChoice  = 0
	MenuItemAction  = 1
	MenuItemOverlay = 2
	MenuFlagCycle   = 1

	OverlayFlagVisible    = 1
	OverlayFlagUpdateOnly = 2
	OverlayFlagGraphics   = 4
	OverlayTitleMax       = 32
	OverlayStatusMax      = 48
	OverlaySoftMax        = 24
	OverlayTextMax        = 2048

	DemodEvtMenu    = 1
	DemodEvtSoftkey = 2
	DemodEvtOverlay = 3
	DemodEvtTune    = 4
	DemodEvtTouch   = 5
)

type DemodState struct {
	CenterHz, DemodHz                uint64
	SpanHz, BandwidthHz, Port, Flags uint32
	SignalDBmx10                     int32
	VolumePct                        uint32
	OverlayW, OverlayH               uint16
	Reserved                         uint32
}
type DemodConfig struct {
	Mask, BandwidthHz, SourceMode, BwDisplay uint32
	StatusText                               [DemodStatusMax]byte
}
type MenuItem struct {
	ID, Kind, Flags, OptionCount uint8
	Selected                     uint8
	Reserved                     [3]uint8
	Label                        [MenuLabelMax]byte
	Options                      [MenuMaxOptions][MenuValueMax]byte
}
type Menu struct {
	Target, Count uint32
	Items         [MenuMaxItems]MenuItem
}
type Overlay struct {
	Flags      uint32
	X, Y, W, H uint16
	Title      [OverlayTitleMax]byte
	Status     [OverlayStatusMax]byte
	Soft       [4][OverlaySoftMax]byte
}
type DemodEvent struct {
	Kind, Target, ItemID uint32
	Value, Extra         int32
}

func ReadDemodState(out *DemodState) int32  { return fixed(44, out) }
func DemodConfigure(cfg *DemodConfig) int32 { return fixed(45, cfg) }
func DemodMenuSet(menu *Menu) int32 {
	if menu == nil || menu.Count > MenuMaxItems {
		return -22
	}
	return host(46, unsafe.Pointer(menu), 8+menu.Count*uint32(unsafe.Sizeof(MenuItem{})))
}
func DemodOverlay(ov *Overlay) int32       { return fixed(47, ov) }
func ReadDemodEvent(out *DemodEvent) int32 { return fixed(48, out) }
func DemodOverlayText(text string) int32 {
	if len(text) > OverlayTextMax {
		return -22
	}
	return host(49, unsafe.Pointer(unsafe.StringData(text)), uint32(len(text)))
}

func Exit() { host(14, nil, 0); panic("KC_EXIT returned") }

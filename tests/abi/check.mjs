// Copyright (c) 2026 Mfweb
// SPDX-License-Identifier: MIT

// Run each independently compiled client against the same ABI byte fixtures.
import { readFileSync } from "node:fs";
import assert from "node:assert/strict";

for (const file of process.argv.slice(2)) {
    const seen = [];
    const exited = {};
    const { instance } = await WebAssembly.instantiate(readFileSync(file), { kc: {
        call(op, address, size) {
            seen.push(op);
            const bytes = new Uint8Array(instance.exports.memory.buffer, address, size);
            const v = new DataView(bytes.buffer, address, size);
            switch (op) {
            case 1: assert.equal(size, 16); v.setUint32(12, 6, true); return 16;
            case 2: assert.equal(size, 4); v.setUint32(0, 0xfffffff1, true); return 4;
            case 3: assert.equal(size, 8); v.setInt32(4, -3, true); return 8;
            case 4: assert.equal(new TextDecoder().decode(bytes), "SDK ✓"); return 0;
            case 5: assert.equal(size, 4); assert.equal(v.getUint32(0, true), 1); return 0;
            case 6:
                assert.equal(size, 12);
                assert.deepEqual(Array.from({length: 6}, (_,i)=>v.getUint16(i*2,true)), [3,5,2,1,0xf800,31]);
                return 0;
            case 7:
                assert.equal(size, 32); assert.equal(v.getBigUint64(0,true), 5500000000n);
                assert.deepEqual(Array.from({length: 6}, (_,i)=>v.getUint32(8+i*4,true)), [100000,2,1,7000,2000,12000]);
                return 0;
            case 8: assert.equal(size, 0); return 0;
            case 9: assert.equal(size, 24+4096*4); v.setFloat32(24,-73.5,true); return 28;
            case 27: case 10: assert.equal(size, 24+2000*8); v.setInt32(28,-1234567,true); return 32;
            case 11: assert.equal(size, 24+2000*4); v.setFloat32(24,0.5,true); return 28;
            case 12: assert.equal(size,32); v.setInt32(12,-123456,true); return 16;
            case 13: assert.equal(size,16); v.setUint16(12,321,true); return 16;
            case 15: assert.equal(size,8); bytes[0]=68; return 1;
            case 16: assert.equal(size,32); assert.equal(v.getBigUint64(0,true),5000000000n); assert.equal(v.getInt32(8,true),-80); return 0;
            case 17: assert.equal(size,32); v.setUint32(16,5,true); return 32;
            case 18: assert.equal(size,4); assert.equal(v.getUint32(0,true),1); return 0;
            case 19: case 25: case 26: assert.equal(size,0); return 0;
            case 20: if (size === 56) {assert.equal(bytes[8],65); return 0;} assert.equal(size,8); assert.equal(v.getUint32(4,true),50); return 0;
            case 21: if (size === 440) {assert.equal(bytes[392],66); return 0;} assert.equal(size,392); assert.equal(bytes[132],65); return 0;
            case 22: assert.equal(size,4); assert.equal(v.getUint32(0,true),2); return 0;
            case 23: assert.equal(size,4); assert.equal(v.getFloat32(0,true),0.25); return 0;
            case 24: assert.equal(size,4); v.setFloat32(0,-0.125,true); return 4;
            case 28:
                assert.equal(size, 72);
                v.setUint32(0, 9, true);
                v.setFloat32(16, 180.5, true);
                v.setFloat32(28, 101325.0, true);
                return 72;
            case 29:
                assert.equal(size, 24);
                v.setBigInt64(0, 1764000000n, true);
                v.setInt32(12, 28800, true);
                v.setUint32(16, 3, true);
                return 24;
            case 30:
                assert.equal(size, 112);
                bytes.set(new TextEncoder().encode("cfg.bin\0"), 0);
                v.setUint32(48, 3, true);
                return 56;
            case 31:
                assert.equal(size, 56);
                assert.equal(new TextDecoder().decode(bytes.subarray(0, 7)), "cfg.bin");
                assert.equal(v.getUint32(48, true), 0);
                assert.equal(v.getUint32(52, true), 16);
                bytes.set(new TextEncoder().encode("OK!"), 0);
                return 3;
            case 32:
                assert.equal(size, 67);
                assert.equal(new TextDecoder().decode(bytes.subarray(0, 7)), "cfg.bin");
                assert.equal(v.getUint32(52, true), 3);
                assert.equal(v.getUint32(56, true), 1);
                assert.equal(new TextDecoder().decode(bytes.subarray(64, 67)), "OK!");
                return 0;
            case 33:
                assert.equal(size, 48);
                assert.equal(new TextDecoder().decode(bytes.subarray(0, 7)), "cfg.bin");
                return 0;
            case 34:
                assert.equal(size, 88);
                bytes[0] = 3;
                bytes[1] = 63;
                v.setInt16(20, 195, true);
                v.setInt32(24, -125, true);
                v.setBigUint64(80, 9650000n, true);
                return 88;
            case 35:
                assert.equal(size, 104);
                v.setUint32(0, 0x123456, true);
                bytes[4] = 5;
                v.setUint16(8, 212, true);
                bytes.set(new TextEncoder().encode("CNR-1\0"), 12);
                return 52;
            case 36:
                assert.equal(size, 140);
                v.setUint32(0, 4, true);
                bytes[4] = 0;
                bytes[5] = 1;
                bytes.set(new TextEncoder().encode("DRM Live\0"), 8);
                return 140;
            case 37:
                assert.equal(size, 8);
                assert.equal(v.getUint32(0, true), 15);
                assert.deepEqual(Array.from(bytes.subarray(4, 8)), [1, 2, 1, 2]);
                return 0;
            case 38:
                assert.equal(size, 96);
                v.setUint32(0, 3, true);
                v.setUint32(4, 3, true);
                v.setUint32(8, 31, true);
                v.setUint32(12, 4096, true);
                v.setBigUint64(40, 18600000000n, true);
                v.setBigUint64(80, 1000000001n, true);
                v.setBigUint64(88, 6000000000n, true);
                return 96;
            case 39:
                assert.equal(size, 24);
                assert.equal(v.getUint32(0, true), 250000);
                assert.equal(v.getUint32(4, true), 2);
                assert.equal(v.getUint32(8, true), 3);
                assert.equal(v.getUint32(12, true), 0);
                assert.deepEqual([v.getInt16(16, true), v.getInt16(18, true), v.getInt16(20, true), v.getInt16(22, true)], [16384, -8192, -16384, 8192]);
                return 2;
            case 14: assert.equal(size,0); throw exited;
            case 40:
                assert.equal(size,16);
                v.setUint32(4,40000000,true);
                return size;
            case 41:
                assert.equal(size,20);
                assert.deepEqual([0,4,8,12,16].map(i=>v.getInt32(i,true)),[3,5000,0,-20,600]);
                return 0;
            case 42:
                assert.equal(size,1052);
                v.setUint32(8,2,true);
                v.setUint32(28,0,true);
                v.setUint32(32,0x80000001,true);
                return 36;
            case 43:
                assert.equal(size,8);
                assert.equal(v.getUint32(0,true),0);
                assert.equal(v.getUint32(4,true),0xffffffff);
                return 0;
            case 50:
                assert.equal(size, 4);
                assert.equal(v.getUint32(0, true), 1);
                return 0;
            case 51:
                assert.equal(size, 24);
                v.setBigUint64(0, 1n << 4n, true);
                v.setBigUint64(8, 1n << 4n, true);
                v.setUint32(16, 1, true);
                v.setUint32(20, 1, true);
                return 24;
            default: assert.fail("unexpected operation "+op);
            }
        }
    }});
    try { instance.exports.kc_main(); assert.fail("guest returned before Exit"); }
    catch (err) { if (err !== exited) throw err; }
    assert.deepEqual(seen, [1,2,3,4,5,6,7,8,9,10,27,11,12,13,15,16,17,18,19,20,21,22,23,24,25,26,20,21,28,29,30,32,31,33,34,35,36,37,38,39,40,41,42,43,50,51,14]);
    console.log(file + " PASS (45 ABI calls)");
}

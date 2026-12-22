// Runs Granny's own decoder of packed textures in Ghidra's emulator, to compare our decoder with it.
// The output has three bytes for each pixel, red green blue, or four with alpha when the flags have bit 0.
// args: <width> <height> <flags> <packed-file> <output-file>
import java.math.BigInteger;
import java.nio.file.Files;
import java.nio.file.Paths;

import ghidra.app.emulator.EmulatorHelper;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.Symbol;

public class DecodeTexture extends OdlScript {
    private static final long STACK_TOP = 0x7ff00000L;
    private static final long RETURN_SENTINEL = 0x7ffe0000L;
    private static final long HEAP_ALLOC = 0x7ffd0000L;
    private static final long HEAP_FREE = 0x7ffd0010L;
    private static final long PROCESS_HEAP = 0x7ffd0020L;
    private static final long LAYOUTS = 0x10000000L;
    private static final long PACKED = 0x10001000L;
    private static final long OUTPUT = 0x20000000L;
    private static final long HEAP = 0x30000000L;

    private EmulatorHelper emulator;
    private long heapTop = HEAP;

    @Override
    public void run() throws Exception {
        String[] arguments = getScriptArgs();
        int width = Integer.decode(arguments[0]);
        int height = Integer.decode(arguments[1]);
        int flags = Integer.decode(arguments[2]);
        byte[] packed = Files.readAllBytes(Paths.get(arguments[3]));
        int bytesPerPixel = (flags & 1) != 0 ? 4 : 3;

        Function decoder = resolveFunction("_GrannyBinkDecompressTexture@32");
        emulator = new EmulatorHelper(currentProgram);
        try {
            hookImport("HeapAlloc", HEAP_ALLOC);
            hookImport("HeapFree", HEAP_FREE);
            hookImport("GetProcessHeap", PROCESS_HEAP);
            emulator.setBreakpoint(toAddr(RETURN_SENTINEL));

            // A pixel layout: bytes per pixel, then the shift and the bit count of red, green, blue and alpha.
            int[] layout = {bytesPerPixel, 0, 8, 16, bytesPerPixel == 4 ? 24 : 0, 8, 8, 8, bytesPerPixel == 4 ? 8 : 0};
            for (int i = 0; i < layout.length; ++i) {
                emulator.writeMemoryValue(toAddr(LAYOUTS + 4 * i), 4, layout[i]);
            }
            emulator.writeMemory(toAddr(PACKED), java.util.Arrays.copyOf(packed, packed.length + 64));
            int outputSize = width * height * bytesPerPixel;
            emulator.writeMemory(toAddr(OUTPUT), new byte[outputSize]);

            long[] stack = {RETURN_SENTINEL, width, height, flags, packed.length, PACKED, LAYOUTS,
                    (long) width * bytesPerPixel, OUTPUT};
            emulator.writeRegister(emulator.getStackPointerRegister(), STACK_TOP);
            for (int i = 0; i < stack.length; ++i) {
                emulator.writeMemoryValue(toAddr(STACK_TOP + 4 * i), 4, stack[i]);
            }
            emulator.writeRegister(emulator.getPCRegister(), decoder.getEntryPoint().getOffset());

            for (;;) {
                if (!emulator.run(monitor)) {
                    out("stopped at " + emulator.getExecutionAddress() + ": " + emulator.getLastError());
                    return;
                }
                long at = emulator.getExecutionAddress().getOffset();
                if (at == RETURN_SENTINEL) {
                    break;
                }
                if (at == HEAP_ALLOC) {
                    long size = argument(3);
                    long block = heapTop;
                    heapTop += (size + 0x1f) & ~0xfL;
                    emulator.writeMemory(toAddr(block), new byte[(int) size]);
                    leave(block, 3);
                } else if (at == HEAP_FREE) {
                    leave(1, 3);
                } else if (at == PROCESS_HEAP) {
                    leave(1, 0);
                } else {
                    out("stopped at " + emulator.getExecutionAddress());
                    return;
                }
            }
            Files.write(Paths.get(arguments[4]), emulator.readMemory(toAddr(OUTPUT), outputSize));
            out("decoded " + width + " x " + height + ", " + outputSize + " bytes");
        } finally {
            emulator.dispose();
        }
    }

    // Makes the slot through which the program calls an imported function point to `target`.
    private void hookImport(String name, long target) throws Exception {
        boolean found = false;
        for (Symbol symbol : currentProgram.getSymbolTable().getSymbols(name)) {
            if (!symbol.isExternal()) {
                continue;
            }
            for (Reference reference : symbol.getReferences()) {
                Address slot = reference.getFromAddress();
                if (reference.getReferenceType().isData() && slot.isMemoryAddress()) {
                    emulator.writeMemoryValue(slot, 4, target);
                    found = true;
                }
            }
        }
        if (!found) {
            throw new IllegalStateException("no import slot of " + name);
        }
        emulator.setBreakpoint(toAddr(target));
    }

    private long argument(int number) throws Exception {
        BigInteger value = emulator.readStackValue(4 * number, 4, false);
        return value.longValue();
    }

    // Returns from a stdcall function that took `arguments` values off the stack.
    private void leave(long result, int arguments) throws Exception {
        long returnTo = argument(0);
        long stack = emulator.readRegister(emulator.getStackPointerRegister()).longValue();
        emulator.writeRegister("EAX", result);
        emulator.writeRegister(emulator.getStackPointerRegister(), stack + 4 + 4L * arguments);
        emulator.writeRegister(emulator.getPCRegister(), returnTo);
    }
}

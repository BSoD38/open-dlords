// Prints the decompiled C of each function. Output is for local study only
// and must not be copied into the repository.
// args: <address-or-function>...
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.database.SpecExtension;
import ghidra.program.model.listing.Function;

public class Decompile extends OdlScript {
    @Override
    public void run() throws Exception {
        ignoreStackCookieChecks();
        DecompInterface decompiler = new DecompInterface();
        decompiler.openProgram(currentProgram);
        for (String argument : getScriptArgs()) {
            Function function = resolveFunction(argument);
            if (function == null) {
                out("// no function at " + argument);
                continue;
            }
            DecompileResults results = decompiler.decompileFunction(function, 120, monitor);
            out("// ---- " + function.getName() + " @ " + function.getEntryPoint());
            out(results.decompileCompleted() ? results.getDecompiledFunction().getC() : "// " + results.getErrorMessage());
        }
        decompiler.dispose();
    }

    // The check preserves EAX, but the decompiler assumes every call clobbers it and
    // then loses the return value of any function that ends with one.
    private void ignoreStackCookieChecks() throws Exception {
        boolean found = false;
        for (Function check : getGlobalFunctions("__security_check_cookie")) {
            if (!found) {
                new SpecExtension(currentProgram).addReplaceCompilerSpecExtension(
                        "<callfixup name=\"odl_cookie_check\"><pcode><body><![CDATA[ECX = ECX;]]></body></pcode></callfixup>",
                        monitor);
                found = true;
            }
            check.setCallFixup("odl_cookie_check");
        }
    }
}

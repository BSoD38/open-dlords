// Lists the code that addresses each offset of a fixed range, such as record 0 of a table
// that the game indexes with a register. Offsets are grouped by referencing function.
// args: <start> <length>
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.Reference;

import java.util.Map;
import java.util.TreeMap;

public class TableRefs extends OdlScript {
    @Override
    public void run() throws Exception {
        String[] arguments = getScriptArgs();
        Address start = currentProgram.getAddressFactory().getAddress(arguments[0]);
        long length = Long.decode(arguments[1]);

        Map<String, TreeMap<Long, String>> offsetsByFunction = new TreeMap<>();
        for (long offset = 0; offset < length; offset++) {
            for (Reference reference : getReferencesTo(start.add(offset))) {
                Function function = getFunctionContaining(reference.getFromAddress());
                String name = function == null
                        ? "(no function) " + reference.getFromAddress()
                        : function.getEntryPoint() + " " + function.getName();
                String access = reference.getReferenceType().isWrite() ? "w"
                        : reference.getReferenceType().isRead() ? "r" : "a";
                offsetsByFunction.computeIfAbsent(name, key -> new TreeMap<>()).merge(offset, access,
                        (before, added) -> before.contains(added) ? before : before + added);
            }
        }
        for (Map.Entry<String, TreeMap<Long, String>> function : offsetsByFunction.entrySet()) {
            StringBuilder line = new StringBuilder(function.getKey()).append(':');
            for (Map.Entry<Long, String> offset : function.getValue().entrySet()) {
                line.append(String.format(" %x=%s", offset.getKey(), offset.getValue()));
            }
            out(line.toString());
        }
    }
}

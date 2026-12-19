// Lists defined strings matching a regex, with the code that references each.
// args: <regex>
import ghidra.program.model.listing.Data;
import ghidra.program.model.listing.DataIterator;
import ghidra.program.model.symbol.Reference;
import java.util.regex.Pattern;

public class StringRefs extends OdlScript {
    @Override
    public void run() throws Exception {
        Pattern pattern = Pattern.compile(getScriptArgs()[0], Pattern.CASE_INSENSITIVE);
        DataIterator items = currentProgram.getListing().getDefinedData(true);
        while (items.hasNext()) {
            Data data = items.next();
            if (!data.hasStringValue()) {
                continue;
            }
            String value = String.valueOf(data.getValue());
            if (!pattern.matcher(value).find()) {
                continue;
            }
            out(data.getAddress() + " \"" + value.replace("\n", "\\n") + "\"");
            for (Reference reference : getReferencesTo(data.getAddress())) {
                out("    <- " + describe(reference.getFromAddress()));
            }
        }
    }
}

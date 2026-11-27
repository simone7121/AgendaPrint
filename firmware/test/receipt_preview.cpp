// Actual native renderer -> PGM fixtures. Synthetic events, no Google or printer.
#include "receipt.h"
#include <fstream>
#include <string>
void write(const std::string& path,const agenda::Receipt& receipt) {
    if(!receipt.valid()) throw receipt.error();
    std::ofstream output(path,std::ios::binary);
    output<<"P5\n384 "<<receipt.height()<<"\n255\n";
    for(int y=0;y<receipt.height();++y) {
        auto row=receipt.row(y);
        for(unsigned x=0;x<384;++x) output.put(row[x/8]&(1<<(x%8))?0:255);
    }
}
int main(int argc,char** argv) {
    if(argc!=2) return 2;
    const std::string base=argv[1];
    write(base+"/receipt-mockup.pgm",agenda::make_receipt(agenda::receipt_demo_day,agenda::receipt_demo_events()));
    agenda::Event simple;simple.title="Solo titolo, niente luogo né note";simple.start="2026-11-28T09:00:00+01:00";simple.end="2026-11-28T10:00:00+01:00";
    write(base+"/receipt-simple.pgm",agenda::make_receipt(20261128,{simple}));
    simple.title="Riunione di coordinamento e verifica delle attività per la città";
    simple.location="Sala delle riunioni, secondo piano, ingresso in Via dell'Università 123, Napoli";
    simple.description="Perché è importante: portare il caffè e più copie.\nSeconda riga: già pronto, però controllare l'orario!\n\nUltimo paragrafo, senza tagliare il testo.";
    write(base+"/receipt-long.pgm",agenda::make_receipt(20260930,{simple}));
    simple.all_day=true;simple.title="Attività per tutta la giornata";simple.location.clear();simple.description.clear();
    write(base+"/receipt-all-day.pgm",agenda::make_receipt(20261128,{simple}));
    write(base+"/receipt-empty.pgm",agenda::make_receipt(20261128,{}));
}

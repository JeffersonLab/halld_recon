using namespace RooFit;
TH1* GetHistogram(TFile *f, int counter, int ph_bin) {
    stringstream ss_c; ss_c << counter;
    TH2I *h2 = (TH2I*)f->Get("TAGH_timewalk/Timewalk/TAGHRF_tdcTimeDiffVsPulseHeight_"+TString(ss_c.str()));
    stringstream ss_ph; ss_ph << ph_bin;
    TH1 *h;
    if (counter == 0 && ph_bin == 0) {
        const int N = 40;
        h = h2->ProjectionY(TString(h2->GetName())+"_"+TString(ss_ph.str()),1,N+1);
        h->SetTitle("TAGH TDC timing - relative to RF, all counters");
    }
    else {
        h = h2->ProjectionY(TString(h2->GetName())+"_"+TString(ss_ph.str()),ph_bin,ph_bin);
        h->SetTitle("TAGH counter "+TString(ss_c.str())+", Pulse-height bin "+TString(ss_ph.str()));
    }
    h->GetXaxis()->SetTitle("time(TDC) - time(RF) [ns]");
    return h;
}
double GetMode(TH1 *h) {
    if (h->GetEntries() == 0.0) return 999.0;
    int max_bin = h->GetMaximumBin();
    double max = h->GetBinContent(max_bin);
    if (max < 7.0) return 999.0;
    return h->GetBinCenter(max_bin);
}
void WriteGaussianFitResults(ofstream &fout, TH1 *h, int counter, int ph_bin) {
    TString sep = ",";
    double mode = GetMode(h);
    if (h->GetEntries() < 100.0 || mode == 999.0) {
        if (counter > 0) fout << counter << sep << ph_bin << sep << h->GetEntries() << sep << 0.0 << sep << 0.0 << sep << 0.0 << endl;
        return;
    }

    bool useThird = (counter >= 261 && counter <= 274 && ph_bin >= 3 && ph_bin <= 19);

    // Robust main-peak anchor. In the edge counters a narrow spike can be taller
    // than the real peak, so find the peak on a smoothed copy instead of the raw
    // max bin. Normal counters keep the raw mode (model unchanged).
    double peak = mode;
    if (useThird) {
        TH1 *hs = (TH1*)h->Clone("hs_smooth");
        hs->SetDirectory(0);
        hs->Smooth(2);
        peak = hs->GetBinCenter(hs->GetMaximumBin());
        delete hs;
    }

    double xlow  = useThird ? (peak - 1.6) : (mode - 1.0);
    double xhigh = useThird ? (peak + 1.0) : (mode + 1.0);

    RooRealVar x("TDC time difference","TDC time difference [ns]",xlow,xhigh);
    RooDataHist data("data","data",RooArgList(x),h);

    // gauss1 = main peak (mean/sigma1 are what get published). In the edge branch,
    // lock the mean near the robust peak and raise the width floor so it can't
    // collapse onto a narrow spike.
    double mLo  = useThird ? (peak - 0.15) : xlow;
    double mHi  = useThird ? (peak + 0.15) : xhigh;
    double s1Lo = useThird ? 0.05 : 0.01;
    RooRealVar mean("mean","mean",peak,mLo,mHi);
    RooRealVar sigma1("sigma1","sigma1",0.2,s1Lo,0.4);
    RooGaussian gauss1("gauss1","gauss1",x,mean,sigma1);

    // gauss2 = wide component. Left FREE to wander (tails, or the right shoulder).
    RooRealVar mean2("mean2","mean2",peak,xlow,xhigh);
    RooRealVar sigma2("sigma2","sigma2",0.7,0.3,3.0);
    RooGaussian gauss2("gauss2","gauss2",x,mean2,sigma2);

    // gauss3 = left satellite. Bounded strictly left of the main peak (gap) so it
    // can't hijack it, but still able to reach the satellite ~0.23 ns to the left.
    RooRealVar mean3("mean3","mean3", peak-0.25, xlow, peak-0.18);
    RooRealVar sigma3("sigma3","sigma3",0.1,0.05,0.6);
    RooGaussian gauss3("gauss3","gauss3",x,mean3,sigma3);

    RooRealVar f1("f1","f1",0.75,0.01,1.);
    RooRealVar f2("f2","f2",0.5,0.01,1.);

    RooAddPdf *model = 0;
    if (useThird)
        model = new RooAddPdf("doubleGauss","doubleGauss",
                              RooArgList(gauss1,gauss2,gauss3),
                              RooArgList(f1,f2));
    else
        model = new RooAddPdf("doubleGauss","doubleGauss",
                              RooArgList(gauss1,gauss2),
                              RooArgList(f1));

    model->fitTo(data,PrintLevel(-1));

    // Make plot
    TCanvas *canvas = new TCanvas("c","c",800,500);
    canvas->SetBatch(kTRUE);
    RooPlot *plot = x.frame();
    plot->SetTitle(h->GetTitle());
    plot->SetXTitle(h->GetXaxis()->GetTitle());
    plot->SetYTitle("TAGH hits");
    plot->SetTitleOffset(1.1,"Y");
    data.plotOn(plot);
    model->plotOn(plot,LineColor(kRed));
    plot->Draw();
    model->plotOn(plot,Components("gauss1"),LineColor(kBlue),LineStyle(kDashed));
    model->plotOn(plot,Components("gauss2"),LineColor(kGreen),LineStyle(kDashed));
    if (useThird)
        model->plotOn(plot,Components("gauss3"),LineColor(kMagenta),LineStyle(kDashed));
    if (counter == 0)
        model->paramOn(plot,Layout(0.56,0.9,0.9),Format("NEU",AutoPrecision(1)));
    else
        model->paramOn(plot,Layout(0.15,0.45,0.9),Format("NEU",AutoPrecision(1)));
    plot->Draw();
    if (counter == 0) {
        canvas->Print("overall_gaussian_fit.gif");
    }
    else {
        stringstream ss; ss << counter;
        system(TString("mkdir -p fits_gaussian/counter_"+ss.str()).Data());
        canvas->Print("fits_gaussian/counter_"+TString(ss.str())+"/"+TString(h->GetName())+".gif");
    }
    delete canvas; delete plot; delete model;

    if (counter > 0) fout << counter << sep << ph_bin << sep << h->GetEntries() << sep << mean.getVal() << sep << mean.getError() << sep << sigma1.getVal() << endl;
}
int gaussian_fits_Spring2026(TString rootFile, bool doAllFits) {
    TFile *f = new TFile(rootFile,"read");
    if (doAllFits) {
        system("mkdir -p gaussian-fits-csv");
        for (int i = 1; i <= 274; i++) { // counters
            stringstream ss; ss << i;
            ofstream fout; fout.open("gaussian-fits-csv/counter_"+TString(ss.str())+".txt");
            for (int j = 1; j <= 41; j++) { // pulse-height bins
                TH1 *h = GetHistogram(f,i,j);
                WriteGaussianFitResults(fout,h,i,j);
            }
            fout.close();
        }
    }
    // Do overall fit
    ofstream fout; TH1 *h_overall = GetHistogram(f,0,0); WriteGaussianFitResults(fout,h_overall,0,0);
    return 0;
}

package collectors;

import java.io.IOException;
import java.util.List;

import reference.ReferenceCsv;

/**************************************************************************************************
 * Writes every value the collectors report, for housing.CollectorReferenceDump. It lives in
 * package collectors because most of the collectors' getters are package-private (Recorder reads
 * them from the same package).
 *
 * Each value is a case prefix + name, one row per element (index 0 for a single value). The bid
 * and offer prices before clearing are left out (their number and sum are reported, as the
 * numbers of buyers and sellers and the average prices).
 *************************************************************************************************/
public final class StatsProbe {

    private StatsProbe() {}

    static void ints(ReferenceCsv csv, String c, int... values) throws IOException {
        for (int i = 0; i < values.length; i++) csv.writeInt(c, i, values[i]);
    }

    static void doubles(ReferenceCsv csv, String c, double... values) throws IOException {
        for (int i = 0; i < values.length; i++) csv.writeDouble(c, i, values[i]);
    }

    /** Sale or rental market statistics; prices are the prices getMaxQualityForPrice is asked for. */
    public static void market(ReferenceCsv csv, String p, HousingMarketStats s, double[] prices) throws IOException {
        ints(csv, p + "nBuyers", s.getnBuyers());
        ints(csv, p + "nBTLBuyers", s.getnBTLBuyers());
        ints(csv, p + "nSellers", s.getnSellers());
        ints(csv, p + "nNewSellers", s.getnNewSellers());
        ints(csv, p + "nBTLSellers", s.getnBTLSellers());
        ints(csv, p + "nUnsoldNewBuild", s.getnUnsoldNewBuild());
        ints(csv, p + "nSales", s.getnSales());
        ints(csv, p + "nSalesArray", s.getnSalesArray());
        ints(csv, p + "nFTBSales", s.getnFTBSales());
        ints(csv, p + "nBTLSales", s.getnBTLSales());
        doubles(csv, p + "expAvMonthsOnMarketPerQuality", s.getExpAvMonthsOnMarketPerQuality());
        ints(csv, p + "nSalesPerQuality", s.getnSalesPerQuality());
        doubles(csv, p + "expAvMonthsOnMarket", s.getExpAvMonthsOnMarket());
        doubles(csv, p + "expAvSalePricePerQuality", s.getExpAvSalePricePerQuality());
        doubles(csv, p + "expAvSalePrice", s.getExpAvSalePrice());
        doubles(csv, p + "HPI", s.getHPI());
        doubles(csv, p + "HPIRecord", s.getHPIRecord().getValues());
        doubles(csv, p + "annualHPA", s.getAnnualHPA());
        doubles(csv, p + "longTermHPA", s.getLongTermHPA());
        doubles(csv, p + "QoQHousePriceGrowth", s.getQoQHousePriceGrowth());
        doubles(csv, p + "avBidPrice", s.getAvBidPrice());
        doubles(csv, p + "avOfferPrice", s.getAvOfferPrice());
        doubles(csv, p + "avSalePrice", s.getAvSalePrice());
        doubles(csv, p + "avMonthsOnMarket", s.getAvMonthsOnMarket());
        doubles(csv, p + "avSalePricePerQuality", s.getAvSalePricePerQuality());
        int[] maxQuality = new int[prices.length];
        for (int i = 0; i < prices.length; i++) maxQuality[i] = s.getMaxQualityForPrice(prices[i]);
        ints(csv, p + "maxQualityForPrice", maxQuality);
        if (s instanceof RentalMarketStats) {
            RentalMarketStats r = (RentalMarketStats) s;
            doubles(csv, p + "avOccupancyPerQuality", r.getAvOccupancyPerQuality());
            doubles(csv, p + "avFlowYieldPerQuality", r.getAvFlowYieldPerQuality());
            doubles(csv, p + "avFlowYield", r.getAvFlowYield());
            doubles(csv, p + "expAvFlowYield", r.getExpAvFlowYield());
        }
    }

    public static void households(ReferenceCsv csv, String p, HouseholdStats s) throws IOException {
        ints(csv, p + "nBTL", s.getnBTL());
        ints(csv, p + "nActiveBTL", s.getnActiveBTL());
        ints(csv, p + "nBTLOwnerOccupier", s.getnBTLOwnerOccupier());
        ints(csv, p + "nBTLHomeless", s.getnBTLHomeless());
        ints(csv, p + "nBTLBankruptcies", s.getnBTLBankruptcies());
        ints(csv, p + "nNonBTLOwnerOccupier", s.getnNonBTLOwnerOccupier());
        ints(csv, p + "nRenting", s.getnRenting());
        ints(csv, p + "nNonBTLHomeless", s.getnNonBTLHomeless());
        ints(csv, p + "nNonBTLBankruptcies", s.getnNonBTLBankruptcies());
        doubles(csv, p + "activeBTLAnnualisedNetTotalIncome", s.getActiveBTLAnnualisedNetTotalIncome());
        doubles(csv, p + "ownerOccupierAnnualisedNetTotalIncome", s.getOwnerOccupierAnnualisedNetTotalIncome());
        doubles(csv, p + "rentingAnnualisedNetTotalIncome", s.getRentingAnnualisedNetTotalIncome());
        doubles(csv, p + "homelessAnnualisedNetTotalIncome", s.getHomelessAnnualisedNetTotalIncome());
        doubles(csv, p + "avStockYield", s.getAvStockYield());
        doubles(csv, p + "nonHousingConsumption", s.getNonHousingConsumption());
        doubles(csv, p + "rentalCashOutflow", s.getRentalCashOutflow());
        doubles(csv, p + "downpaymentCashOutflow", s.getDownpaymentCashOutflow());
        doubles(csv, p + "mortgagePrincipalPayment", s.getMortgagePrincipalPayment());
        doubles(csv, p + "mortgageInterestPayment", s.getMortgageInterestPayment());
        doubles(csv, p + "totalFinancialWealth", s.getTotalFinancialWealth());
        doubles(csv, p + "totalHousingNetWealth", s.getTotalHousingNetWealth());
        doubles(csv, p + "totalHousingGrossWealth", s.getTotalHousingGrossWealth());
        ints(csv, p + "nEmptyHouses", s.getnEmptyHouses());
        doubles(csv, p + "BTLStockFraction", s.getBTLStockFraction());
        ints(csv, p + "nNonBTLBidsAboveExpAvSalePrice", s.getnNonBTLBidsAboveExpAvSalePrice());
        ints(csv, p + "nBTLBidsAboveExpAvSalePrice", s.getnBTLBidsAboveExpAvSalePrice());
    }

    public static void credit(ReferenceCsv csv, String p, CreditSupply s) throws IOException {
        for (int slot = 0; slot < s.getOO_ltv().size(); slot++) {
            doubles(csv, p + "OO_ltv;slot=" + slot, unbox(s.getOO_ltv().get(slot)));
            doubles(csv, p + "OO_lti;slot=" + slot, unbox(s.getOO_lti().get(slot)));
        }
        doubles(csv, p + "BTL_ltv_sums", s.getBTL_ltv_sums());
        doubles(csv, p + "interestRate", s.getInterestRate());
        ints(csv, p + "nStockMortgages", s.getnStockMortgages());
        ints(csv, p + "nNewMortgagesArray", s.getnNewMortgagesArray());
        ints(csv, p + "nNewFTBMortgages", s.getnNewFTBMortgages());
        ints(csv, p + "nNewFTBMortgagesArray", s.getnNewFTBMortgagesArray());
        ints(csv, p + "nNewFTBMortgagesToBTL", s.getnNewFTBMortgagesToBTL());
        ints(csv, p + "nNewHMMortgages", s.getnNewHMMortgages());
        ints(csv, p + "nNewBTLMortgages", s.getnNewBTLMortgages());
        ints(csv, p + "nNewBTLMortgagesArray", s.getnNewBTLMortgagesArray());
        doubles(csv, p + "totalBTLCredit", s.getTotalBTLCredit());
        doubles(csv, p + "totalOOCredit", s.getTotalOOCredit());
        doubles(csv, p + "netCreditGrowth", s.getNetCreditGrowth());
        doubles(csv, p + "newCreditToFTB", s.getNewCreditToFTB());
        doubles(csv, p + "newCreditToHM", s.getNewCreditToHM());
        doubles(csv, p + "newCreditToBTL", s.getNewCreditToBTL());
        doubles(csv, p + "newCreditTotal", s.getNewCreditTotal());
    }

    public static void core(ReferenceCsv csv, String p, CoreIndicators s) throws IOException {
        doubles(csv, p + "ownerOccupierLTVMeanAboveMedian", s.getOwnerOccupierLTVMeanAboveMedian());
        doubles(csv, p + "ownerOccupierLTIMeanAboveMedian", s.getOwnerOccupierLTIMeanAboveMedian());
        doubles(csv, p + "buyToLetLTVMean", s.getBuyToLetLTVMean());
        doubles(csv, p + "householdCreditGrowth", s.getHouseholdCreditGrowth());
        doubles(csv, p + "mortgageDebtToIncome", s.getMortgageDebtToIncome());
        doubles(csv, p + "OOMortgageDebtToIncome", s.getOOMortgageDebtToIncome());
        ints(csv, p + "mortgageApprovals", s.getMortgageApprovals());
        ints(csv, p + "housingTransactions", s.getHousingTransactions());
        ints(csv, p + "advancesToFTB", s.getAdvancesToFTB());
        ints(csv, p + "advancesToBTL", s.getAdvancesToBTL());
        ints(csv, p + "advancesToHM", s.getAdvancesToHM());
        doubles(csv, p + "housePriceGrowth", s.getHousePriceGrowth());
        doubles(csv, p + "priceToIncome", s.getPriceToIncome());
        doubles(csv, p + "avStockRentalYield", s.getAvStockRentalYield());
        doubles(csv, p + "interestRateSpread", s.getInterestRateSpread());
    }

    static double[] unbox(List<Double> values) {
        double[] result = new double[values.size()];
        for (int i = 0; i < result.length; i++) result[i] = values.get(i);
        return result;
    }
}
